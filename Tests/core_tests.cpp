// Testes do núcleo: (1) autotestes de SHA-256 e FFT; (2) cada pasta sintética precisa produzir
// exatamente os achados do gabarito (exportado por tools/export_expected.py para expected.tsv).
//   barline_core_tests <pasta test_data/synthetic>
#include "Core/Fft.h"
#include "Core/FolderChecks.h"
#include "Core/Sha256.h"
#include "Core/WavScan.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using Finding = std::pair<std::string, std::string>; // (arquivo, tipo)

static int failures = 0;

static void check (bool ok, const std::string& what)
{
    if (! ok)
    {
        std::cout << "  FALHA: " << what << "\n";
        ++failures;
    }
}

static void selfTests()
{
    barline::Sha256 a;
    a.update ("abc", 3);
    check (a.finishHex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 de 'abc'");

    barline::Sha256 b; // mensagem de 1.000.000 de 'a', em pedaços irregulares
    const std::string chunk (997, 'a');
    std::size_t left = 1000000;
    while (left > 0)
    {
        const auto n = std::min (left, chunk.size());
        b.update (chunk.data(), n);
        left -= n;
    }
    check (b.finishHex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "SHA-256 de 1.000.000 x 'a'");

    // FFT: um seno puro cai no bin certo, e forward + inverse devolve o original.
    const std::size_t n = 1024;
    barline::FftPlan plan (n);
    std::vector<barline::Cx> x (n), orig (n);
    for (std::size_t i = 0; i < n; ++i)
        orig[i].re = x[i].re = std::sin (2.0 * std::acos (-1.0) * 50.0 * double (i) / double (n));
    plan.forward (x.data());
    std::size_t peak = 0;
    for (std::size_t i = 1; i < n / 2; ++i)
        if (std::hypot (x[i].re, x[i].im) > std::hypot (x[peak].re, x[peak].im))
            peak = i;
    check (peak == 50, "FFT: pico do seno no bin 50");
    plan.inverse (x.data());
    double err = 0.0;
    for (std::size_t i = 0; i < n; ++i)
        err = std::max (err, std::fabs (x[i].re / double (n) - orig[i].re));
    check (err < 1e-9, "FFT: forward + inverse devolve o sinal");
    std::cout << (failures == 0 ? "[OK   ] autotestes (SHA-256, FFT)\n" : "[FALHA] autotestes\n");
}

int main (int argc, char** argv)
{
    selfTests();
    if (argc < 2)
        return failures ? 1 : 0;

    const fs::path root = argv[1];
    std::ifstream tsv (root / "expected.tsv");
    if (! tsv)
    {
        std::cout << "[FALHA] não achei " << (root / "expected.tsv").string() << " (rode tools/export_expected.py)\n";
        return 1;
    }

    // folder \t reference \t file \t type   (file e type vazios = pasta sem erros)
    std::map<std::string, std::string> reference;
    std::map<std::string, std::set<Finding>> expected;
    for (std::string line; std::getline (tsv, line);)
    {
        if (line.empty() || line[0] == '#')
            continue;
        std::vector<std::string> f;
        std::stringstream ss (line);
        for (std::string cell; std::getline (ss, cell, '\t');)
            f.push_back (cell);
        f.resize (4);
        reference[f[0]] = f[1];
        auto& set = expected[f[0]];
        if (! f[2].empty())
            set.insert ({ f[2], f[3] });
    }

    int foldersFailed = 0;
    for (const auto& [folder, exp] : expected)
    {
        const auto before = failures;
        const fs::path dir = root / folder;
        std::vector<barline::FileStats> stems;
        barline::FileStats ref;
        const bool haveRef = ! reference[folder].empty();
        if (haveRef)
            ref = barline::scanWavFile (root / folder / reference[folder]);
        for (const auto& e : fs::directory_iterator (dir))
            if (e.is_regular_file() && e.path().extension() == ".wav")
                stems.push_back (barline::scanWavFile (e.path()));

        std::set<Finding> got;
        for (const auto& i : barline::analyzeFolder (stems, haveRef ? &ref : nullptr))
            got.insert ({ i.file, barline::toString (i.type) });

        for (const auto& f : exp)
            check (got.count (f) > 0, "NÃO detectado: " + f.first + " / " + f.second);
        for (const auto& f : got)
            check (exp.count (f) > 0, "falso positivo: " + f.first + " / " + f.second);

        const bool ok = failures == before;
        std::cout << (ok ? "[OK   ] " : "[FALHA] ") << folder << " (" << exp.size() << " erro(s) esperado(s))\n";
        foldersFailed += ok ? 0 : 1;
    }
    std::cout << "\n" << expected.size() - foldersFailed << "/" << expected.size() << " pastas conferem\n";
    return failures == 0 ? 0 : 1;
}
