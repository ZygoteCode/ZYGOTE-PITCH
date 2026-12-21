// zpitch_trackbench - runs the pitch tracker over many recordings (one thread per core share) and writes every
// estimate, for comparison with reference pitch tracks (Analysis/Python/tracker_eval.py).
//
//   zpitch_trackbench list.txt out.bin [--classic] [--threads N]
//
// list.txt: one WAV path per line. out.bin (little endian): for every file, in the order of the list,
//   int32 rows, float32 sample rate, then rows x 7 float32:
//   time of the frame centre (s), f0 (Hz, 0 = unvoiced), candidate f0, confidence, P(voiced), aperiodicity, level (dB).
// A file that cannot be read has rows = -1.

#include "DSP/Analysis/PitchTracker.h"
#include "WavFile.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#endif

using namespace zygote;
using namespace zygote::pitch;

namespace
{
std::vector<float> track (const tools::AudioData& in, bool classic)
{
    const double fs = in.sampleRate;
    PitchTracker t;
    t.prepare (fs, 50.0, 2000.0); // as in SourceTracker
    if (classic)
        t.setMode (PitchTracker::Mode::Classic);
    const int hop = std::max (32, (int) std::lround (256.0 * fs / 48000.0)), len = t.frameLength(), n = in.numSamples();
    std::vector<double> frame ((std::size_t) len);
    std::vector<float> out;
    out.reserve ((std::size_t) (n / hop + 1) * 7);
    for (int end = hop - 1; end < n; end += hop)
    {
        for (int i = 0; i < len; ++i)
        {
            const int k = end - len + 1 + i;
            double x = 0.0;
            if (k >= 0)
                for (const auto& ch : in.channels)
                    x += ch[(std::size_t) k];
            frame[(std::size_t) i] = x / (double) in.channels.size();
        }
        const auto e = t.analyse (frame.data());
        for (double v : { (end - t.analysisDelay()) / fs, e.voiced ? e.f0Hz : 0.0, e.candidateF0Hz, e.confidence, e.voicedProbability,
                          e.aperiodicity, e.rmsDb })
            out.push_back ((float) v);
    }
    return out;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf (stderr, "usage: zpitch_trackbench list.txt out.bin [--classic] [--threads N]\n");
        return 2;
    }
    bool classic = false;
    int threads = std::max (1, (int) std::thread::hardware_concurrency() * 2 / 3);
    for (int i = 3; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--classic") == 0)
            classic = true;
        else if (std::strcmp (argv[i], "--threads") == 0 && i + 1 < argc)
            threads = std::max (1, std::atoi (argv[++i]));
    }
#if defined(_WIN32)
    SetPriorityClass (GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#endif
    std::vector<std::string> files;
    std::ifstream list (argv[1]);
    for (std::string line; std::getline (list, line);)
    {
        while (! line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (! line.empty())
            files.push_back (line);
    }
    struct Result { std::vector<float> rows; float fs = 0.0f; bool ok = false; };
    std::vector<Result> results (files.size());
    std::atomic<std::size_t> next { 0 };
    std::vector<std::thread> pool;
    for (int k = 0; k < threads; ++k)
        pool.emplace_back ([&] {
            for (std::size_t i = next++; i < files.size(); i = next++)
            {
                tools::AudioData in;
                std::string error;
                if (! tools::readWav (files[i], in, error) || in.numChannels() < 1)
                    continue;
                results[i] = { track (in, classic), (float) in.sampleRate, true };
            }
        });
    for (auto& t : pool)
        t.join();
    std::ofstream out (argv[2], std::ios::binary);
    std::size_t failed = 0;
    for (const auto& r : results)
    {
        const std::int32_t rows = r.ok ? (std::int32_t) (r.rows.size() / 7) : -1;
        failed += r.ok ? 0 : 1;
        out.write (reinterpret_cast<const char*> (&rows), 4);
        out.write (reinterpret_cast<const char*> (&r.fs), 4);
        out.write (reinterpret_cast<const char*> (r.rows.data()), (std::streamsize) (r.rows.size() * 4));
    }
    std::printf ("%zu files, %zu unreadable, %d threads\n", files.size(), failed, threads);
    return failed == files.size() ? 1 : 0;
}
