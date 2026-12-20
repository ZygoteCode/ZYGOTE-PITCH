#include "DSP/Core/Fft.h"

#include "DSP/Core/MathUtils.h"

namespace zygote::pitch
{
void RealFft::prepare (int order)
{
    n = 1 << order;
    half = n / 2;
    bitReverse.assign ((std::size_t) half, 0);
    int bits = 0;
    while ((1 << bits) < half)
        ++bits;
    for (int i = 0; i < half; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            if (i & (1 << b))
                r |= 1 << (bits - 1 - b);
        bitReverse[(std::size_t) i] = r;
    }
    twiddles.resize ((std::size_t) std::max (1, half / 2));
    for (int k = 0; k < half / 2; ++k)
        twiddles[(std::size_t) k] = std::polar (1.0, -kTwoPi * k / half);
    splitTwiddles.resize ((std::size_t) half + 1);
    for (int k = 0; k <= half; ++k)
        splitTwiddles[(std::size_t) k] = std::polar (1.0, -kTwoPi * k / n);
    work.assign ((std::size_t) half, Complex {});
}

void RealFft::complexFft (Complex* data, bool inv) noexcept
{
    for (int i = 0; i < half; ++i)
    {
        const int j = bitReverse[(std::size_t) i];
        if (j > i)
            std::swap (data[i], data[j]);
    }
    for (int len = 2; len <= half; len <<= 1)
    {
        const int step = half / len;
        const int h = len / 2;
        for (int start = 0; start < half; start += len)
        {
            for (int k = 0; k < h; ++k)
            {
                Complex w = twiddles[(std::size_t) (k * step)];
                if (inv)
                    w = std::conj (w);
                const Complex a = data[start + k];
                const Complex b = data[start + k + h] * w;
                data[start + k] = a + b;
                data[start + k + h] = a - b;
            }
        }
    }
}

void RealFft::forward (const double* input, Complex* output) noexcept
{
    // Pack even/odd samples into a half-size complex sequence.
    for (int i = 0; i < half; ++i)
        work[(std::size_t) i] = Complex (input[2 * i], input[2 * i + 1]);
    complexFft (work.data(), false);
    // Split: X[k] = E[k] + W^k O[k], with E/O recovered from Z[k] and conj(Z[half - k]).
    const Complex z0 = work[0];
    output[0] = Complex (z0.real() + z0.imag(), 0.0);
    output[half] = Complex (z0.real() - z0.imag(), 0.0);
    for (int k = 1; k < half; ++k)
    {
        const Complex zk = work[(std::size_t) k];
        const Complex zc = std::conj (work[(std::size_t) (half - k)]);
        const Complex e = 0.5 * (zk + zc);
        const Complex o = Complex (0.0, -0.5) * (zk - zc);
        output[k] = e + splitTwiddles[(std::size_t) k] * o;
    }
}

void RealFft::inverse (const Complex* input, double* output) noexcept
{
    // Rebuild Z[k] = E[k] + j O[k] from the Hermitian half spectrum, then inverse half FFT.
    for (int k = 0; k < half; ++k)
    {
        const Complex xk = input[k];
        const Complex xc = std::conj (input[half - k]);
        const Complex e = 0.5 * (xk + xc);
        const Complex o = 0.5 * (xk - xc) * std::conj (splitTwiddles[(std::size_t) k]);
        work[(std::size_t) k] = e + Complex (0.0, 1.0) * o;
    }
    complexFft (work.data(), true);
    const double scale = 1.0 / half;
    for (int i = 0; i < half; ++i)
    {
        output[2 * i] = work[(std::size_t) i].real() * scale;
        output[2 * i + 1] = work[(std::size_t) i].imag() * scale;
    }
}

} // namespace zygote::pitch
