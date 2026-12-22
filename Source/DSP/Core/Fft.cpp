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
        static Cx make (double re, double im) noexcept { return { _mm_set_pd (im, re) }; }
        void store (std::complex<double>* p) const noexcept { _mm_storeu_pd (reinterpret_cast<double*> (p), v); }
        void store (double* re, double* im) const noexcept
        {
            _mm_storel_pd (re, v);
            _mm_storeh_pd (im, v);
        }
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
        static Cx make (double r, double i) noexcept { return { r, i }; }
        void store (std::complex<double>* p) const noexcept { *p = { re, im }; }
        void store (double* r, double* i) const noexcept
        {
            *r = re;
            *i = im;
        }
        friend Cx operator+ (Cx a, Cx b) noexcept { return { a.re + b.re, a.im + b.im }; }
        friend Cx operator- (Cx a, Cx b) noexcept { return { a.re - b.re, a.im - b.im }; }
        friend Cx operator* (Cx a, Cx b) noexcept { return { a.re * b.re - a.im * b.im, a.im * b.re + a.re * b.im }; }
        Cx conj() const noexcept { return { re, -im }; }
        Cx timesMinusJ() const noexcept { return { im, -re }; }
        Cx swapped() const noexcept { return { im, re }; }
        Cx scaled (double s) const noexcept { return { re * s, im * s }; }
    };
#endif

    /** Radix-4 butterfly on parts held separately: d * f is (dr fr - di fi, di fr + dr fi), the (c - e) (-j) term is
        ((c - e).im, -(c - e).re), as with one complex number per register. T is double or a pair of them. */
    template <typename T, typename Load, typename Store>
    inline void butterfly (Load load, Store store, int i0, int h, int k, const double* f0r, const double* f0i, const double* f1r,
                           const double* f1i, const double* f2r, const double* f2i) noexcept
    {
        T ar, ai, xr, xi, yr, yi, zr, zi;
        load (i0, ar, ai);
        load (i0 + h, xr, xi);
        load (i0 + 2 * h, yr, yi);
        load (i0 + 3 * h, zr, zi);
        const T g0r = T::at (f0r + k), g0i = T::at (f0i + k), g1r = T::at (f1r + k), g1i = T::at (f1i + k), g2r = T::at (f2r + k), g2i = T::at (f2i + k);
        const T br = xr * g0r - xi * g0i, bi = xi * g0r + xr * g0i;
        const T cr = yr * g1r - yi * g1i, ci = yi * g1r + yr * g1i;
        const T er = zr * g2r - zi * g2i, ei = zi * g2r + zr * g2i;
        const T pr = ar + br, pi = ai + bi, mr = ar - br, mi = ai - bi;
        const T sr = cr + er, si = ci + ei, dr = cr - er, di = ci - ei;
        store (i0, pr + sr, pi + si);
        store (i0 + h, mr + di, mi - dr);
        store (i0 + 2 * h, pr - sr, pi - si);
        store (i0 + 3 * h, mr - di, mi + dr);
    }

    struct One
    {
        double v;
        static One at (const double* p) noexcept { return { *p }; }
        friend One operator+ (One a, One b) noexcept { return { a.v + b.v }; }
        friend One operator- (One a, One b) noexcept { return { a.v - b.v }; }
        friend One operator* (One a, One b) noexcept { return { a.v * b.v }; }
    };
#if ZYGOTE_FFT_SSE2
    struct Two
    {
        __m128d v;
        static Two at (const double* p) noexcept { return { _mm_loadu_pd (p) }; }
        friend Two operator+ (Two a, Two b) noexcept { return { _mm_add_pd (a.v, b.v) }; }
        friend Two operator- (Two a, Two b) noexcept { return { _mm_sub_pd (a.v, b.v) }; }
        friend Two operator* (Two a, Two b) noexcept { return { _mm_mul_pd (a.v, b.v) }; }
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
    // Radix-4 stages of quarter length h: factors of the second, third and fourth element.
    oddStage = (bits & 1) != 0;
    twiddles.clear();
    twiddles.reserve ((std::size_t) std::max (1, 4 * half));
    for (int h = oddStage ? 2 : 1; 4 * h <= half; h *= 4)
    {
        const std::size_t base = twiddles.size();
        twiddles.resize (base + 6 * (std::size_t) h);
        for (int k = 0; k < h; ++k)
        {
            const Complex f0 = std::polar (1.0, -kTwoPi * k / (2.0 * h)), f1 = std::polar (1.0, -kTwoPi * k / (4.0 * h)),
                          f2 = std::polar (1.0, -kTwoPi * 3.0 * k / (4.0 * h));
            twiddles[base + (std::size_t) k] = f0.real();
            twiddles[base + (std::size_t) (h + k)] = f0.imag();
            twiddles[base + (std::size_t) (2 * h + k)] = f1.real();
            twiddles[base + (std::size_t) (3 * h + k)] = f1.imag();
            twiddles[base + (std::size_t) (4 * h + k)] = f2.real();
            twiddles[base + (std::size_t) (5 * h + k)] = f2.imag();
        }
    }
    splitTwiddles.resize ((std::size_t) half / 2 + 1);
    for (int k = 0; k <= half / 2; ++k)
        splitTwiddles[(std::size_t) k] = std::polar (1.0, -kTwoPi * k / n);
    workRe.assign ((std::size_t) half, 0.0);
    workIm.assign ((std::size_t) half, 0.0);
}

void RealFft::complexFft (double* re, double* im) noexcept
{
    if (oddStage)
        for (int i = 0; i < half; i += 2)
        {
            const double ar = re[i], ai = im[i], br = re[i + 1], bi = im[i + 1];
            re[i] = ar + br;
            im[i] = ai + bi;
            re[i + 1] = ar - br;
            im[i + 1] = ai - bi;
        }
    const double* w = twiddles.data();
    for (int h = oddStage ? 2 : 1; 4 * h <= half; h *= 4)
    {
        const double *f0r = w, *f0i = w + h, *f1r = w + 2 * h, *f1i = w + 3 * h, *f2r = w + 4 * h, *f2i = w + 5 * h;
#if ZYGOTE_FFT_SSE2
        if (h >= 2)
        {
            const auto load = [re, im] (int i, Two& r, Two& m) {
                r = Two::at (re + i);
                m = Two::at (im + i);
            };
            const auto store = [re, im] (int i, Two r, Two m) {
                _mm_storeu_pd (re + i, r.v);
                _mm_storeu_pd (im + i, m.v);
            };
            for (int start = 0; start < half; start += 4 * h)
                for (int k = 0; k < h; k += 2)
                    butterfly<Two> (load, store, start + k, h, k, f0r, f0i, f1r, f1i, f2r, f2i);
        }
        else
#endif
        {
            const auto load = [re, im] (int i, One& r, One& m) {
                r = { re[i] };
                m = { im[i] };
            };
            const auto store = [re, im] (int i, One r, One m) {
                re[i] = r.v;
                im[i] = m.v;
            };
            for (int start = 0; start < half; start += 4 * h)
                for (int k = 0; k < h; ++k)
                    butterfly<One> (load, store, start + k, h, k, f0r, f0i, f1r, f1i, f2r, f2i);
        }
        w += 6 * h;
    }
}

void RealFft::forward (const double* input, Complex* output) noexcept
{
    // Pack even/odd samples into a half-size complex sequence, in bit-reversed order.
    double* re = workRe.data();
    double* im = workIm.data();
    for (int i = 0; i < half; ++i)
    {
        const int j = bitReverse[(std::size_t) i];
        re[j] = input[2 * i];
        im[j] = input[2 * i + 1];
    }
    complexFft (re, im);
    // Split: X[k] = E[k] + W^k O[k], with E/O recovered from Z[k] and conj(Z[half - k]);
    // X[half - k] = conj (E[k] - W^k O[k]).
    output[0] = Complex (re[0] + im[0], 0.0);
    output[half] = Complex (re[0] - im[0], 0.0);
    for (int k = 1; k <= half / 2; ++k)
    {
        const Cx zk = Cx::make (re[k], im[k]), zc = Cx::make (re[half - k], im[half - k]).conj();
        const Cx e = (zk + zc).scaled (0.5);
        const Cx o = (zk - zc).scaled (0.5).timesMinusJ() * Cx::load (&splitTwiddles[(std::size_t) k]);
        (e + o).store (output + k);
        if (k != half - k)
            (e - o).conj().store (output + half - k);
    }
}

void RealFft::inverse (const Complex* input, double* output) noexcept
{
    // Rebuild Z[k] = E[k] + j O[k] from the Hermitian half spectrum (in bit-reversed order); the inverse transform is
    // the forward one with real and imaginary parts exchanged before and after.
    double* re = workRe.data();
    double* im = workIm.data();
    const double scale = 1.0 / half;
    for (int k = 0; k <= half / 2; ++k)
    {
        const Cx xk = Cx::load (input + k), xc = Cx::load (input + half - k).conj();
        const Cx e = (xk + xc).scaled (0.5 * scale);
        const Cx o = ((xk - xc).scaled (0.5 * scale) * Cx::load (&splitTwiddles[(std::size_t) k]).conj()).timesMinusJ();
        const int a = bitReverse[(std::size_t) k];
        (e - o).swapped().store (re + a, im + a); // - (-j O) = + j O
        if (k != 0 && k != half - k)
        {
            const int b = bitReverse[(std::size_t) (half - k)];
            (e + o).conj().swapped().store (re + b, im + b);
        }
    }
    complexFft (re, im);
    for (int i = 0; i < half; ++i)
    {
        output[2 * i] = im[i];
        output[2 * i + 1] = re[i];
    }
}

} // namespace zygote::pitch
