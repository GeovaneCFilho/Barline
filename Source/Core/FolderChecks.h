#pragma once

#include "Core/WavScan.h"

#include <string>
#include <vector>

namespace barline
{

enum class IssueType
{
    Unreadable,
    EmptyFile,
    LengthMismatch,
    SampleRateMismatch,
    BitDepthMismatch,
    Clipping,
    Silent,
    Duplicate,
    DualMono,
    MisalignedStart
};

/// Nome estável do tipo (o mesmo usado no gabarito e no relatório), ex.: "length_mismatch".
const char* toString (IssueType type);

struct Issue
{
    std::string file;
    IssueType type;
    std::string detail;   // texto curto para o relatório; vazio se não há o que acrescentar
};

// Regras (as mesmas de tools/verify_test_folders.py e tools/analyze_folder.py):
constexpr std::uint64_t kClipMinSamples = 8;         // 8 ou mais amostras no fundo de escala
constexpr double kDurationToleranceS = 0.001;        // diferença de duração tolerada
constexpr double kMisalignToleranceS = 0.005;        // atraso tolerado frente à mix
constexpr double kMisalignSearchS = 1.0;             // janela de busca do atraso (± 1 s)
constexpr double kMisalignMinNcc = 0.15;             // abaixo disso o stem é esparso demais para medir
constexpr double kMisalignPeakOverZero = 1.5;        // o pico precisa superar 1,5x a correlação em atraso zero

/// Aplica as regras de pasta a um conjunto de stems. `reference` (opcional) é a mix usada
/// só na checagem de alinhamento; ela não é tratada como stem. Resultado ordenado por arquivo e tipo.
std::vector<Issue> analyzeFolder (const std::vector<FileStats>& stems, const FileStats* reference);

} // namespace barline
