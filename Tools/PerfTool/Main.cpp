// zpitch_perf - CPU cost of the ZIPTA engine per quality profile and engine.
//
//   zpitch_perf [seconds] [--cycles] [--rate HZ]
//
// Renders a stereo harmonic test signal (+5 semitones, formant preservation on) and prints the
// real-time factor (processing time / audio time) and the share of one core it represents; each
// value is the fastest of three runs. With --cycles it prints the processor cycles of this thread per second of
// audio instead (Windows): they do not depend on what else runs on the machine, so two versions can be compared on a
// busy one. --rate measures one sample rate only.

#include "DSP/Core/DspInfo.h"
#include "DSP/ZIPTA/ZiptaProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifdef _WIN32
extern "C" __declspec (dllimport) int __stdcall QueryThreadCycleTime (void* thread, unsigned long long* cycles);
extern "C" __declspec (dllimport) void* __stdcall GetCurrentThread();
#endif

using namespace zygote;
using namespace zygote::pitch;

namespace
{
/** Seconds on the wall clock, or millions of cycles spent by this thread. */
double now (bool cycles)
{
#ifdef _WIN32
    if (cycles)
    {
        unsigned long long c = 0;
        QueryThreadCycleTime (GetCurrentThread(), &c);
        return (double) c * 1.0e-6;
    }
#endif
    (void) cycles;
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
}
} // namespace

int main (int argc, char** argv)
{
    double seconds = 10.0, rate = 0.0;
    bool cycles = false;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--cycles") == 0)
            cycles = true;
        else if (std::strcmp (argv[i], "--rate") == 0 && i + 1 < argc)
            rate = std::atof (argv[++i]);
        else
            seconds = std::atof (argv[i]);
    }
#ifndef _WIN32
    if (cycles)
    {
        std::fprintf (stderr, "--cycles needs Windows\n");
        return 2;
    }
#endif
    std::printf ("ZIPTA DSP %s - stereo, +5 st, preservation on, block 512\n", DspInfo::versionString());
    if (cycles)
        std::printf ("%-8s %-15s %-14s %10s %14s\n", "rate", "quality", "engine", "latency", "Mcycles / s");
    else
        std::printf ("%-8s %-15s %-14s %10s %10s %8s\n", "rate", "quality", "engine", "latency", "RT factor", "core %");
    for (double fs : rate > 0.0 ? std::vector<double> { rate } : std::vector<double> { 44100.0, 48000.0, 96000.0 })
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
                    const double t0 = now (cycles);
                    for (int off = 0; off < n; off += 512)
                    {
                        float* ch[2] = { lc.data() + off, rc.data() + off };
                        z.process (ch, 2, std::min (512, n - off));
                    }
                    el = std::min (el, now (cycles) - t0);
                }
                if (cycles)
                    std::printf ("%-8.0f %-15s %-14s %7.1f ms %14.1f\n", fs, qualityName ((QualityMode) q), algorithmName (a),
                                 1000.0 * z.getLatencySamples() / fs, el / seconds);
                else
                    std::printf ("%-8.0f %-15s %-14s %7.1f ms %10.4f %7.1f%%\n", fs, qualityName ((QualityMode) q), algorithmName (a),
                                 1000.0 * z.getLatencySamples() / fs, el / seconds, 100.0 * el / seconds);
            }
    return 0;
}
