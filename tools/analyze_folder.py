#!/usr/bin/env python3
"""Analisa uma pasta de stems (reais ou de teste) com as regras de referência do Barline.

Uso:
    python tools/analyze_folder.py "D:/Projetos/Musica/Stems" [--reference Master] [--json saida.json]

Lê cada WAV uma vez (arquivos grandes não ficam todos na memória), guarda um resumo em cache
e aplica as mesmas regras de tools/verify_test_folders.py. O arquivo de referência (a mix,
em geral "Master") não é tratado como stem: só entra na checagem de alinhamento.

Regras: ver docstring de verify_test_folders.py.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wavio import read_wav  # noqa: E402

CLIP_MIN_SAMPLES = 8
DURATION_TOL_S = 0.001
MISALIGN_TOL_S = 0.005
MISALIGN_SEARCH_S = 1.0
MISALIGN_MIN_NCC = 0.15  # correlação normalizada mínima no pico; abaixo disso o stem é esparso demais para medir
DECIMATION = 8  # a correlação roda em sinal reduzido (resolução de ~0,2 ms a 44,1 kHz)


def file_stats(path: Path, cache: Path) -> dict:
    st = path.stat()
    key = hashlib.sha1(f"{path.name}|{st.st_size}|{st.st_mtime_ns}".encode()).hexdigest()[:16]
    meta_f, sig_f = cache / f"{key}.json", cache / f"{key}.npy"
    if meta_f.exists():
        return json.loads(meta_f.read_text(encoding="utf-8"))

    w = read_wav(path)
    s = w.samples()
    nz = np.flatnonzero(np.any(s != 0, axis=1)) if s.size else np.array([])
    peak = float(np.max(np.abs(s))) if s.size else 0.0
    meta = {
        "file": path.name,
        "sample_rate": w.sample_rate, "bit_depth": w.bit_depth, "float": w.is_float,
        "channels": w.channels, "frames": w.frames, "duration_s": round(w.duration_s, 3),
        "sha1": hashlib.sha1(w.raw).hexdigest(),
        "peak_dbfs": round(20 * np.log10(peak), 2) if peak > 0 else None,
        "full_scale_samples": w.full_scale_count(),
        "silent": bool(w.frames > 0 and nz.size == 0),
        "dual_mono": bool(w.channels == 2 and w.frames > 0 and nz.size > 0
                          and np.array_equal(s[:, 0], s[:, 1])),
        "first_audio_s": round(float(nz[0] / w.sample_rate), 3) if nz.size else None,
    }
    np.save(sig_f, s.mean(axis=1)[::DECIMATION].astype(np.float32))
    meta["signal_cache"] = sig_f.name
    meta_f.write_text(json.dumps(meta), encoding="utf-8")
    return meta


def best_lag(stem: np.ndarray, ref: np.ndarray, rate: float) -> tuple[int, float, float]:
    """Retorna (lag, correlação normalizada no pico, correlação normalizada em lag 0)."""
    n = len(stem) + len(ref)
    corr = np.fft.irfft(np.fft.rfft(stem, n) * np.conj(np.fft.rfft(ref, n)), n)
    m = int(MISALIGN_SEARCH_S * rate)
    window = np.concatenate([corr[: m + 1], corr[-m:]])
    lags = np.concatenate([np.arange(0, m + 1), np.arange(-m, 0)])
    norm = float(np.linalg.norm(stem) * np.linalg.norm(ref)) or 1.0
    i = int(np.argmax(window))  # máximo com sinal (ver verify_test_folders.py)
    return int(lags[i]), float(window[i] / norm), float(corr[0] / norm)


def analyze(stats: dict[str, dict], reference: str | None, cache: Path) -> list[dict]:
    issues: list[dict] = []

    def add(file, type_, **detail):
        issues.append({"file": file, "type": type_, "detail": detail})

    stems = {n: s for n, s in stats.items() if n != reference}
    with_audio = {n: s for n, s in stems.items() if s["frames"] > 0}
    for n, s in stems.items():
        if s["frames"] == 0:
            add(n, "empty_file")
    if not with_audio:
        return issues

    common_dur = Counter(round(s["duration_s"], 3) for s in with_audio.values()).most_common(1)[0][0]
    common_sr = Counter(s["sample_rate"] for s in with_audio.values()).most_common(1)[0][0]
    common_fmt = Counter((s["bit_depth"], s["float"]) for s in with_audio.values()).most_common(1)[0][0]
    for n, s in with_audio.items():
        if abs(s["duration_s"] - common_dur) > DURATION_TOL_S:
            add(n, "length_mismatch", duration_s=s["duration_s"], common_duration_s=common_dur)
        if s["sample_rate"] != common_sr:
            add(n, "sample_rate_mismatch", sample_rate=s["sample_rate"], common=common_sr)
        if (s["bit_depth"], s["float"]) != common_fmt:
            add(n, "bit_depth_mismatch", bit_depth=s["bit_depth"], common=common_fmt[0])
        if s["silent"]:
            add(n, "silent")
        elif s["full_scale_samples"] >= CLIP_MIN_SAMPLES:
            add(n, "clipping", full_scale_samples=s["full_scale_samples"], peak_dbfs=s["peak_dbfs"])
        if s["dual_mono"]:
            add(n, "dual_mono")

    groups: dict[str, list[str]] = defaultdict(list)
    for n, s in with_audio.items():
        if not s["silent"]:
            groups[s["sha1"]].append(n)
    for names in groups.values():
        if len(names) > 1:
            for n in names:
                add(n, "duplicate", same_as=[x for x in names if x != n])

    if reference and reference in stats and stats[reference]["frames"] > 0:
        ref_sig = np.load(cache / stats[reference]["signal_cache"]).astype(np.float64)
        for n, s in with_audio.items():
            if s["silent"] or s["sample_rate"] != stats[reference]["sample_rate"]:
                continue
            sig = np.load(cache / s["signal_cache"]).astype(np.float64)
            rate = s["sample_rate"] / DECIMATION
            lag, ncc, ncc0 = best_lag(sig, ref_sig, rate)
            if abs(lag) / rate > MISALIGN_TOL_S and ncc >= MISALIGN_MIN_NCC and ncc > 1.5 * max(ncc0, 0.0):
                add(n, "misaligned_start", offset_ms=round(1000 * lag / rate, 1), ncc=round(ncc, 2))
    return sorted(issues, key=lambda i: (i["file"], i["type"]))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folder")
    ap.add_argument("--reference", help="trecho do nome do arquivo de referência (ex.: Master)")
    ap.add_argument("--cache", default=None, help="pasta de cache (padrão: <temp>/barline_cache)")
    ap.add_argument("--stats-only", action="store_true", help="só lê e guarda os resumos (para lotes)")
    ap.add_argument("--json", help="salva o relatório em JSON")
    args = ap.parse_args()

    import tempfile
    cache = Path(args.cache) if args.cache else Path(tempfile.gettempdir()) / "barline_cache"
    cache.mkdir(parents=True, exist_ok=True)

    files = sorted(Path(args.folder).glob("*.wav"), key=lambda p: p.name.lower())
    stats = {}
    for p in files:
        try:
            stats[p.name] = file_stats(p, cache)
        except Exception as e:  # arquivo corrompido também é achado
            print(f"ILEGÍVEL: {p.name}: {e}")
    print(f"{len(stats)} arquivo(s) lido(s)")
    if args.stats_only:
        return 0

    ref = None
    if args.reference:
        found = [n for n in stats if args.reference.lower() in n.lower()]
        ref = found[0] if len(found) == 1 else None
        if ref is None:
            print(f"aviso: referência '{args.reference}' não encontrada de forma única: {found}")

    issues = analyze(stats, ref, cache)
    by_file = defaultdict(list)
    for i in issues:
        by_file[i["file"]].append(i)

    print(f"\nReferência: {ref or 'nenhuma (alinhamento não checado)'}")
    if ref:
        r = stats[ref]
        print(f"  pico {r['peak_dbfs']} dBFS, {r['full_scale_samples']} amostra(s) no fundo de escala")
    print(f"\n{len(issues)} achado(s) em {len(by_file)} arquivo(s):")
    for n in sorted(by_file):
        for i in by_file[n]:
            detail = ", ".join(f"{k}={v}" for k, v in i["detail"].items())
            print(f"  {i['type']:22s} {n}" + (f"  ({detail})" if detail else ""))

    if args.json:
        Path(args.json).write_text(json.dumps(
            {"reference": ref, "files": stats, "issues": issues}, ensure_ascii=False, indent=2) + "\n",
            encoding="utf-8")
        print(f"\nRelatório salvo em {args.json}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
