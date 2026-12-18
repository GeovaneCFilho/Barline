#!/usr/bin/env python3
"""Exporta o gabarito sintético para um TSV simples que o teste em C++ consegue ler.

Uso:
    python tools/export_expected.py [--dir test_data/synthetic]

Gera <dir>/expected.tsv com linhas: pasta <TAB> mix de referência <TAB> arquivo <TAB> tipo.
Pasta sem erros vira uma linha com arquivo e tipo vazios.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dir", default="test_data/synthetic")
    root = Path(ap.parse_args().dir)

    gabarito = json.loads((root / "gabarito.json").read_text(encoding="utf-8"))
    lines = ["# gerado por tools/export_expected.py; não edite"]
    for folder, spec in gabarito["folders"].items():
        ref = spec.get("reference_mix", "")
        issues = spec["issues"]
        if not issues:
            lines.append(f"{folder}\t{ref}\t\t")
        for i in issues:
            lines.append(f"{folder}\t{ref}\t{i['file']}\t{i['type']}")
    (root / "expected.tsv").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{len(gabarito['folders'])} pasta(s) exportada(s) para {root / 'expected.tsv'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
