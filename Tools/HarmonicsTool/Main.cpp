// zpitch_harmonics - the levels of the harmonics that the engine reads in recordings of a voice, exactly as the plug-in reads
// them: the data the voice model is made from (Analysis/Python/voice_model.py) and tested on.
//
//   zpitch_harmonics list.txt out.bin [--every MS] [--threads N]
//
// list.txt: one WAV path per line. out.bin (little endian): for every file, in the order of the list,
//   int32 rows (-1 = unreadable), then rows x (4 + kLevels) float32:
//   time (s), f0 (Hz), d ln f0 / dt (1 / s), harmonics read, levels in dB of harmonics 1 .. kLevels (-200 where there is none).

#include "DSP/ZIPTA/ZiptaProcessor.h"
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

using namespace zygote;
using namespace zygote::pitch;

namespace
{
constexpr int kLevels = 96;

std::vector<float> read (const tools::AudioData& in, double every)
{
    ZiptaProcessor z;
    ZiptaParameters p; // Vocal, Balanced; any transposition with the formants held makes the engine read the harmonics
    p.pitchSemitones = -5.0;
    z.setParameters (p);
    z.prepare (in.sampleRate, 512, 1);
    std::vector<float> rows;
    double next = 0.0;
    z.setHarmonicTap ([&] (const SpectralShifter::HarmonicFrame& f) {
        const double t = (double) f.time / in.sampleRate;
        if (! f.whole || t < next)
            return;
        next = t + every;
        rows.push_back ((float) t);
        rows.push_back ((float) f.f0Hz);
        rows.push_back ((float) (f.slope * in.sampleRate));
        rows.push_back ((float) f.count);
        for (int h = 0; h < kLevels; ++h)
            rows.push_back (h < f.count ? (float) (8.685889638065035 * f.level[h]) : -200.0f);
    });
    const int n = in.numSamples(), channels = in.numChannels();
    std::vector<float> block (512);
    for (int at = 0; at < n; at += 512)
    {
        const int len = std::min (512, n - at);
        for (int i = 0; i < len; ++i)
        {
            float x = 0.0f;
            for (const auto& c : in.channels)
                x += c[(std::size_t) (at + i)];
            block[(std::size_t) i] = x / (float) channels;
        }
        float* ptr[1] = { block.data() };
        z.process (ptr, 1, len);
    }
    return rows;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf (stderr, "usage: zpitch_harmonics list.txt out.bin [--every MS] [--threads N]\n");
        return 2;
    }
    double every = 0.020;
    int threads = 4;
    for (int i = 3; i + 1 < argc; ++i)
    {
        if (std::strcmp (argv[i], "--every") == 0)
            every = 0.001 * std::atof (argv[++i]);
        else if (std::strcmp (argv[i], "--threads") == 0)
            threads = std::max (1, std::atoi (argv[++i]));
    }
    std::vector<std::string> files;
    std::ifstream list (argv[1]);
    for (std::string line; std::getline (list, line);)
    {
        while (! line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (! line.empty())
            files.push_back (line);
    }
    std::vector<std::vector<float>> results (files.size());
    std::vector<char> ok (files.size(), 0);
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
                results[i] = read (in, every);
                ok[i] = 1;
            }
        });
    for (auto& t : pool)
        t.join();
    std::ofstream out (argv[2], std::ios::binary);
    std::size_t failed = 0, frames = 0;
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        const std::int32_t rows = ok[i] ? (std::int32_t) (results[i].size() / (4 + kLevels)) : -1;
        failed += ok[i] ? 0 : 1;
        frames += ok[i] ? (std::size_t) rows : 0;
        out.write (reinterpret_cast<const char*> (&rows), 4);
        out.write (reinterpret_cast<const char*> (results[i].data()), (std::streamsize) (results[i].size() * 4));
    }
    std::printf ("%zu files, %zu unreadable, %zu frames\n", files.size(), failed, frames);
    return failed == files.size() ? 1 : 0;
}
