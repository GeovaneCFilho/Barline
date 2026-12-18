#pragma once

#include <cmath>
#include <utility>
#include <cstddef>
#include <vector>

namespace barline
{

struct Cx
{
    double re = 0.0;
    double im = 0.0;
};

/// FFT radix-2 iterativa, em memória, tamanho potência de 2. Sem normalização na inversa.
class FftPlan
{
public:
    explicit FftPlan (std::size_t n) : n_ (n), twiddle_ (n / 2)
    {
        const double pi = std::acos (-1.0);
        for (std::size_t k = 0; k < n_ / 2; ++k)
        {
            const double a = -2.0 * pi * double (k) / double (n_);
            twiddle_[k] = { std::cos (a), std::sin (a) };
        }
    }

    std::size_t size() const { return n_; }

    void forward (Cx* x) const { run (x, false); }
    /// Inversa sem dividir por n: o chamador escala (ou usa a razão entre valores).
    void inverse (Cx* x) const { run (x, true); }

    static std::size_t nextPow2 (std::size_t v)
    {
        std::size_t n = 1;
        while (n < v)
            n <<= 1;
        return n;
    }

private:
    void run (Cx* x, bool inv) const
    {
        for (std::size_t i = 1, j = 0; i < n_; ++i)
        {
            std::size_t bit = n_ >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap (x[i], x[j]);
        }
        for (std::size_t len = 2; len <= n_; len <<= 1)
        {
            const std::size_t half = len / 2, step = n_ / len;
            for (std::size_t i = 0; i < n_; i += len)
            {
                for (std::size_t k = 0; k < half; ++k)
                {
                    Cx w = twiddle_[k * step];
                    if (inv)
                        w.im = -w.im;
                    Cx& a = x[i + k];
                    Cx& b = x[i + k + half];
                    const double tr = b.re * w.re - b.im * w.im;
                    const double ti = b.re * w.im + b.im * w.re;
                    b = { a.re - tr, a.im - ti };
                    a = { a.re + tr, a.im + ti };
                }
            }
        }
    }

    std::size_t n_;
    std::vector<Cx> twiddle_;
};

} // namespace barline
