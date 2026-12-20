// zpitch_perf - CPU cost of the ZIPTA engine per quality profile and engine.
//
//   zpitch_perf [seconds]
//
// Renders a stereo harmonic test signal (+5 semitones, formant preservation on) and prints the
// real-time factor (processing time / audio time) and the share of one core it represents; each
// value is the fastest of three runs.

#include "DSP/Core/DspInfo.h"
#include "DSP/ZIPTA/ZiptaProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace zygote;
using namespace zygote::pitch;

int main (int argc, char** argv)
{
    const double seconds = argc > 1 ? std::atof (argv[1]) : 10.0;
    std::printf ("ZIPTA DSP %s - stereo, +5 st, preservation on, block 512\n", DspInfo::versionString());
    std::printf ("%-8s %-15s %-14s %10s %10s %8s\n", "rate", "quality", "engine", "latency", "RT factor", "core %");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int q = 0; q < kNumQualities; ++q)
            for (Algorithm a : { Algorithm::PhaseVocoder, Algorithm::Psola, Algorithm::Granular, Algorithm::Hybrid })
            {
                ZiptaParameters p = modeDefaults (ProcessingMode::Vocal);
                p.quality = (QualityMode) q;
                p.algorithm = a;
                p.pitchSemitones = 5.0;
                ZiptaProcessor z;
                z.setParameters (p);
                z.prepare (fs, 512, 2);
                const int n = (int) (seconds * fs);
                std::vector<float> l ((std::size_t) n), r ((std::size_t) n);
                for (int i = 0; i < n; ++i)
                {
                    double v = 0.0;
                    for (int k = 1; k <= 20; ++k)
                        v += std::sin (2.0 * 3.141592653589793 * 196.0 * k * i / fs) / k;
                    l[(std::size_t) i] = (float) (0.2 * v);
                    r[(std::size_t) i] = (float) (0.18 * v);
                }
                // Three runs, the fastest kept: other processes can only make a run slower.
                double el = 1.0e30;
                for (int rep = 0; rep < 3; ++rep)
                {
                    auto lc = l, rc = r;
                    z.reset();
                    const auto t0 = std::chrono::steady_clock::now();
                    for (int off = 0; off < n; off += 512)
                    {
                        float* ch[2] = { lc.data() + off, rc.data() + off };
                        z.process (ch, 2, std::min (512, n - off));
                    }
                    el = std::min (el, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
                }
                std::printf ("%-8.0f %-15s %-14s %7.1f ms %10.4f %7.1f%%\n", fs, qualityName ((QualityMode) q), algorithmName (a),
                             1000.0 * z.getLatencySamples() / fs, el / seconds, 100.0 * el / seconds);
            }
    return 0;
}
