#include "Core/Alignment.h"

#include <algorithm>
#include <cmath>

namespace barline
{

ReferenceCorrelator::ReferenceCorrelator (const std::vector<float>& reference, std::size_t maxStemLength)
{
    plan_ = std::make_unique<FftPlan> (FftPlan::nextPow2 (reference.size() + maxStemLength));
    referenceSpectrum_.assign (plan_->size(), Cx {});
    double energy = 0.0;
    for (std::size_t i = 0; i < reference.size(); ++i)
    {
        referenceSpectrum_[i].re = reference[i];
        energy += double (reference[i]) * double (reference[i]);
    }
    referenceNorm_ = std::sqrt (energy);
    plan_->forward (referenceSpectrum_.data());
}

LagResult ReferenceCorrelator::bestLag (const std::vector<float>& stem, long maxLag) const
{
    LagResult out;
    const std::size_t n = plan_->size();
    if (stem.empty() || stem.size() + 1 > n || referenceNorm_ == 0.0)
        return out;

    std::vector<Cx> x (n);
    double energy = 0.0;
    for (std::size_t i = 0; i < stem.size(); ++i)
    {
        x[i].re = stem[i];
        energy += double (stem[i]) * double (stem[i]);
    }
    plan_->forward (x.data());
    // correlação cruzada: X * conj(R); corr[k] = soma de stem[i+k] * ref[i]
    for (std::size_t i = 0; i < n; ++i)
    {
        const Cx a = x[i], r = referenceSpectrum_[i];
        x[i] = { a.re * r.re + a.im * r.im, a.im * r.re - a.re * r.im };
    }
    plan_->inverse (x.data());

    const double norm = std::sqrt (energy) * referenceNorm_ * double (n); // o n desfaz a escala da inversa
    if (norm == 0.0)
        return out;

    const long m = std::min<long> (maxLag, long (n / 2) - 1);
    double best = x[0].re;
    long bestLag = 0;
    for (long k = 1; k <= m; ++k)
    {
        if (x[std::size_t (k)].re > best) { best = x[std::size_t (k)].re; bestLag = k; }
        if (x[n - std::size_t (k)].re > best) { best = x[n - std::size_t (k)].re; bestLag = -k; }
    }
    out.lag = bestLag;
    out.ncc = best / norm;
    out.ncc0 = x[0].re / norm;
    return out;
}

} // namespace barline
