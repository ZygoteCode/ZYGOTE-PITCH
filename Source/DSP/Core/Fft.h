#pragma once

#include <complex>
#include <vector>

namespace zygote::pitch
{
/** Real-input FFT of size N = 2^order, double precision, no allocation after prepare().

    forward: N real samples -> N/2 + 1 complex bins X[k] = sum_n x[n] e^{-j 2 pi k n / N}
    inverse: N/2 + 1 complex bins (Hermitian spectrum) -> N real samples, scaled by 1/N, so
             inverse(forward(x)) == x up to rounding.
    Implementation: an N/2-point iterative radix-4 complex FFT (one radix-2 stage when log2 (N/2) is odd)
    of the even/odd-packed signal, followed by the standard split step (docs/MATHEMATICS.md section 1.1).
    The complex FFT keeps real and imaginary parts in separate arrays, two butterflies per SSE2 operation; every
    value goes through the same operations in the same order as one complex number per register would. */
class RealFft
{
public:
    using Complex = std::complex<double>;

    void prepare (int order);
    [[nodiscard]] int size() const noexcept { return n; }
    [[nodiscard]] int numBins() const noexcept { return n / 2 + 1; }

    void forward (const double* input, Complex* output) noexcept;
    void inverse (const Complex* input, double* output) noexcept;

private:
    void complexFft (double* re, double* im) noexcept; // data in bit-reversed order

    int n = 0, half = 0;
    bool oddStage = false;
    std::vector<int> bitReverse;          // half-size permutation
    std::vector<double> twiddles;         // factors of the radix-4 stages, in the order of use: per stage of quarter
                                          // length h, six rows of h (real and imaginary part of the three factors)
    std::vector<Complex> splitTwiddles;   // e^{-j 2 pi k / n}, k <= half / 2
    std::vector<double> workRe, workIm;   // half-size scratch
};

} // namespace zygote::pitch
