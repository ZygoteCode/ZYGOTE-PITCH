#include "DSP/Core/Fft.h"

#include "DSP/Core/MathUtils.h"

#if defined(_M_X64) || defined(__SSE2__)
 #define ZYGOTE_FFT_SSE2 1
 #include <emmintrin.h>
#else
 #define ZYGOTE_FFT_SSE2 0
#endif

namespace zygote::pitch
{
namespace
{
    /** One complex number in a register (SSE2 on x64, plain doubles elsewhere: same operations). */
#if ZYGOTE_FFT_SSE2
    struct Cx
    {
        __m128d v;
        static Cx load (const std::complex<double>* p) noexcept { return { _mm_loadu_pd (reinterpret_cast<const double*> (p)) }; }
        void store (std::complex<double>* p) const noexcept { _mm_storeu_pd (reinterpret_cast<double*> (p), v); }
        friend Cx operator+ (Cx a, Cx b) noexcept { return { _mm_add_pd (a.v, b.v) }; }
        friend Cx operator- (Cx a, Cx b) noexcept { return { _mm_sub_pd (a.v, b.v) }; }
        friend Cx operator* (Cx a, Cx b) noexcept
        {
            const __m128d re = _mm_mul_pd (a.v, _mm_unpacklo_pd (b.v, b.v));
            const __m128d im = _mm_mul_pd (_mm_shuffle_pd (a.v, a.v, 1), _mm_unpackhi_pd (b.v, b.v));
            return { _mm_add_pd (re, _mm_xor_pd (im, _mm_set_pd (0.0, -0.0))) };
        }
        Cx conj() const noexcept { return { _mm_xor_pd (v, _mm_set_pd (-0.0, 0.0)) }; }
        Cx timesMinusJ() const noexcept { return { _mm_xor_pd (_mm_shuffle_pd (v, v, 1), _mm_set_pd (-0.0, 0.0)) }; } // (im, -re)
        Cx swapped() const noexcept { return { _mm_shuffle_pd (v, v, 1) }; }
        Cx scaled (double s) const noexcept { return { _mm_mul_pd (v, _mm_set1_pd (s)) }; }
    };
#else
    struct Cx
    {
        double re, im;
        static Cx load (const std::complex<double>* p) noexcept { return { p->real(), p->imag() }; }
        void store (std::complex<double>* p) const noexcept { *p = { re, im }; }
        friend Cx operator+ (Cx a, Cx b) noexcept { return { a.re + b.re, a.im + b.im }; }
        friend Cx operator- (Cx a, Cx b) noexcept { return { a.re - b.re, a.im - b.im }; }
        friend Cx operator* (Cx a, Cx b) noexcept { return { a.re * b.re - a.im * b.im, a.im * b.re + a.re * b.im }; }
        Cx conj() const noexcept { return { re, -im }; }
        Cx timesMinusJ() const noexcept { return { im, -re }; }
        Cx swapped() const noexcept { return { im, re }; }
        Cx scaled (double s) const noexcept { return { re * s, im * s }; }
    };
#endif
} // namespace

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
    // Radix-4 stages of quarter length h: factors of the second, third and fourth element, in the order of use.
    oddStage = (bits & 1) != 0;
    twiddles.clear();
    twiddles.reserve ((std::size_t) std::max (1, 2 * half));
    for (int h = oddStage ? 2 : 1; 4 * h <= half; h *= 4)
        for (int k = 0; k < h; ++k)
        {
            twiddles.push_back (std::polar (1.0, -kTwoPi * k / (2.0 * h)));
            twiddles.push_back (std::polar (1.0, -kTwoPi * k / (4.0 * h)));
            twiddles.push_back (std::polar (1.0, -kTwoPi * 3.0 * k / (4.0 * h)));
        }
    splitTwiddles.resize ((std::size_t) half / 2 + 1);
    for (int k = 0; k <= half / 2; ++k)
        splitTwiddles[(std::size_t) k] = std::polar (1.0, -kTwoPi * k / n);
    work.assign ((std::size_t) half, Complex {});
}

void RealFft::complexFft (Complex* data) noexcept
{
    for (int i = 0; i < half; ++i)
    {
        const int j = bitReverse[(std::size_t) i];
        if (j > i)
            std::swap (data[i], data[j]);
    }
    if (oddStage)
        for (int i = 0; i < half; i += 2)
        {
            const Cx a = Cx::load (data + i), b = Cx::load (data + i + 1);
            (a + b).store (data + i);
            (a - b).store (data + i + 1);
        }
    const Complex* w = twiddles.data();
    for (int h = oddStage ? 2 : 1; 4 * h <= half; h *= 4)
    {
        for (int start = 0; start < half; start += 4 * h)
        {
            Complex* d = data + start;
            const Complex* f = w;
            for (int k = 0; k < h; ++k, f += 3)
            {
                const Cx a = Cx::load (d + k);
                const Cx b = Cx::load (d + k + h) * Cx::load (f);
                const Cx c = Cx::load (d + k + 2 * h) * Cx::load (f + 1);
                const Cx e = Cx::load (d + k + 3 * h) * Cx::load (f + 2);
                const Cx p = a + b, m = a - b, s = c + e, u = (c - e).timesMinusJ();
                (p + s).store (d + k);
                (m + u).store (d + k + h);
                (p - s).store (d + k + 2 * h);
                (m - u).store (d + k + 3 * h);
            }
        }
        w += 3 * h;
    }
}

void RealFft::forward (const double* input, Complex* output) noexcept
{
    // Pack even/odd samples into a half-size complex sequence.
    for (int i = 0; i < half; ++i)
        work[(std::size_t) i] = Complex (input[2 * i], input[2 * i + 1]);
    complexFft (work.data());
    // Split: X[k] = E[k] + W^k O[k], with E/O recovered from Z[k] and conj(Z[half - k]);
    // X[half - k] = conj (E[k] - W^k O[k]).
    const Complex z0 = work[0];
    output[0] = Complex (z0.real() + z0.imag(), 0.0);
    output[half] = Complex (z0.real() - z0.imag(), 0.0);
    for (int k = 1; k <= half / 2; ++k)
    {
        const Cx zk = Cx::load (&work[(std::size_t) k]), zc = Cx::load (&work[(std::size_t) (half - k)]).conj();
        const Cx e = (zk + zc).scaled (0.5);
        const Cx o = (zk - zc).scaled (0.5).timesMinusJ() * Cx::load (&splitTwiddles[(std::size_t) k]);
        (e + o).store (output + k);
        if (k != half - k)
            (e - o).conj().store (output + half - k);
    }
}

void RealFft::inverse (const Complex* input, double* output) noexcept
{
    // Rebuild Z[k] = E[k] + j O[k] from the Hermitian half spectrum; the inverse transform is the
    // forward one with real and imaginary parts exchanged before and after.
    const double scale = 1.0 / half;
    for (int k = 0; k <= half / 2; ++k)
    {
        const Cx xk = Cx::load (input + k), xc = Cx::load (input + half - k).conj();
        const Cx e = (xk + xc).scaled (0.5 * scale);
        const Cx o = ((xk - xc).scaled (0.5 * scale) * Cx::load (&splitTwiddles[(std::size_t) k]).conj()).timesMinusJ();
        (e - o).swapped().store (&work[(std::size_t) k]); // - (-j O) = + j O
        if (k != 0 && k != half - k)
            (e + o).conj().swapped().store (&work[(std::size_t) (half - k)]);
    }
    complexFft (work.data());
    for (int i = 0; i < half; ++i)
    {
        output[2 * i] = work[(std::size_t) i].imag();
        output[2 * i + 1] = work[(std::size_t) i].real();
    }
}

} // namespace zygote::pitch
