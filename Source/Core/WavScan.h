#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace barline
{

/// A correlação com a mix roda num sinal mono reduzido: 1 de cada kDecimation frames
/// (a 44,1 kHz dá resolução de ~0,2 ms). Igual ao oráculo em tools/analyze_folder.py.
constexpr int kDecimation = 8;

/// Resumo de um arquivo WAV, calculado lendo o áudio uma única vez, em blocos
/// (o arquivo inteiro nunca fica na memória).
struct FileStats
{
    std::string file;               // nome do arquivo, sem pasta
    bool readable = false;
    std::string error;              // preenchido quando readable == false

    int sampleRate = 0;
    int bitDepth = 0;
    int channels = 0;
    bool isFloat = false;
    std::uint64_t frames = 0;
    double durationS = 0.0;

    std::string audioHash;          // SHA-256 dos bytes de áudio (frames completos)
    double peak = 0.0;              // pico absoluto, faixa nominal [0, 1]
    std::uint64_t fullScaleSamples = 0;
    bool silent = false;            // tem amostras, mas todas são zero
    bool dualMono = false;          // estéreo com L == R em todas as amostras (e não silencioso)
    double firstAudioS = -1.0;      // instante da primeira amostra não nula (-1 se não há)

    std::vector<float> decimated;   // mono reduzido, para a checagem de alinhamento
};

/// Lê e resume um WAV (PCM 16/24/32 bits, float 32/64; também WAVE_FORMAT_EXTENSIBLE).
/// Nunca lança exceção: problemas viram readable == false com a mensagem em `error`.
FileStats scanWavFile (const std::filesystem::path& path);

} // namespace barline
