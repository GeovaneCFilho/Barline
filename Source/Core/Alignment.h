#pragma once

#include "Core/Fft.h"

#include <memory>
#include <vector>

namespace barline
{

/// Resultado da correlação cruzada entre um stem e a mix de referência.
struct LagResult
{
    long lag = 0;       // em amostras do sinal reduzido; positivo = stem atrasado em relação à mix
    double ncc = 0.0;   // correlação normalizada no pico (-1 a 1)
    double ncc0 = 0.0;  // correlação normalizada com atraso zero
};

/// Guarda o espectro da mix para reutilizar em todos os stems da pasta.
class ReferenceCorrelator
{
public:
    /// maxStemLength: o maior stem que será comparado (define o tamanho da FFT).
    ReferenceCorrelator (const std::vector<float>& reference, std::size_t maxStemLength);

    /// maxLag: janela de busca, em amostras, para os dois lados.
    /// Máximo COM sinal: o módulo confundiria meia-onda de um tom grave (fase invertida) com atraso.
    LagResult bestLag (const std::vector<float>& stem, long maxLag) const;

private:
    std::unique_ptr<FftPlan> plan_;
    std::vector<Cx> referenceSpectrum_;
    double referenceNorm_ = 0.0;
};

} // namespace barline
