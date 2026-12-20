#pragma once

#include "DSP/Core/MathUtils.h"

#include <vector>

namespace zygote::pitch
{
/** Periodic Hann window w[n] = 0.5 - 0.5 cos(2 pi n / N), n = 0..N-1 (periodic, so that shifted
    copies at hop N/O sum to a constant for O >= 2, and Hann^2 sums to 3/8 O for O >= 3). */
inline void fillHann (std::vector<double>& w, int n)
{
    w.resize ((std::size_t) n);
    for (int i = 0; i < n; ++i)
        w[(std::size_t) i] = 0.5 - 0.5 * std::cos (kTwoPi * i / n);
}

/** Gain that makes analysis window * synthesis window overlap-add to unity at hop `hop`:
    1 / sum_m wa[n - m hop] ws[n - m hop], evaluated (it is constant for the windows used). */
inline double overlapAddNormalisation (const std::vector<double>& wa, const std::vector<double>& ws, int hop)
{
    const int n = (int) wa.size();
    double sum = 0.0;
    for (int i = 0; i < n; i += hop)
        sum += wa[(std::size_t) i] * ws[(std::size_t) i];
    // sum over all frames covering sample 0 of a long stream == sum over i = 0, hop, 2 hop, ...
    return sum > 0.0 ? 1.0 / sum : 1.0;
}

} // namespace zygote::pitch
