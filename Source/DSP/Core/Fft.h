#pragma once

#include <complex>
#include <vector>

namespace zygote::pitch
{
/** Real-input FFT of size N = 2^order, double precision, no allocation after prepare().

    forward: N real samples -> N/2 + 1 complex bins X[k] = sum_n x[n] e^{-j 2 pi k n / N}
    inverse: N/2 + 1 complex bins (Hermitian spectrum) -> N real samples, scaled by 1/N, so
             inverse(forward(x)) == x up to rounding.
    Implementation: an N/2-point iterative radix-2 complex FFT of the even/odd-packed signal,
    followed by the standard split step (docs/MATHEMATICS.md section 1.1). */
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
    void complexFft (Complex* data, bool inverse) noexcept;

    int n = 0, half = 0;
    std::vector<int> bitReverse;          // half-size permutation
    std::vector<Complex> twiddles;        // e^{-j 2 pi k / half}, k < half / 2
    std::vector<Complex> splitTwiddles;   // e^{-j 2 pi k / n}, k <= half
    std::vector<Complex> work;            // half-size scratch
};

} // namespace zygote::pitch
