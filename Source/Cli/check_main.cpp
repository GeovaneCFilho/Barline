// barline_check: analisa uma pasta de stems pela linha de comando com as regras do núcleo.
//   barline_check <pasta> [--reference <trecho do nome da mix>]
#include "Core/FolderChecks.h"
#include "Core/WavScan.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "uso: barline_check <pasta> [--reference <trecho do nome>]\n";
        return 2;
    }
    const fs::path folder = argv[1];
    std::string refPart;
    for (int i = 2; i + 1 < argc; ++i)
        if (std::string (argv[i]) == "--reference")
            refPart = argv[i + 1];

    std::vector<fs::path> wavs;
    for (const auto& e : fs::directory_iterator (folder))
    {
        auto ext = e.path().extension().string();
        std::transform (ext.begin(), ext.end(), ext.begin(), [] (unsigned char c) { return char (std::tolower (c)); });
        if (e.is_regular_file() && ext == ".wav")
            wavs.push_back (e.path());
    }
    std::sort (wavs.begin(), wavs.end());

    std::vector<barline::FileStats> stems;
    barline::FileStats reference;
    bool haveReference = false;
    for (const auto& p : wavs)
    {
        auto s = barline::scanWavFile (p);
        if (! refPart.empty() && s.file.find (refPart) != std::string::npos)
        {
            if (haveReference)
            {
                std::cerr << "aviso: mais de um arquivo casa com '" << refPart << "'; usando o primeiro\n";
                continue;
            }
            reference = std::move (s);
            haveReference = true;
        }
        else
            stems.push_back (std::move (s));
    }

    std::cout << stems.size() + (haveReference ? 1 : 0) << " arquivo(s) lido(s)\n";
    if (haveReference)
        std::cout << "Referência: " << reference.file << "\n";

    const auto issues = barline::analyzeFolder (stems, haveReference ? &reference : nullptr);
    std::cout << issues.size() << " achado(s):\n";
    for (const auto& i : issues)
        std::cout << "  " << barline::toString (i.type) << "  " << i.file
                  << (i.detail.empty() ? "" : "  (" + i.detail + ")") << "\n";
    return 0;
}
