// zpitch_analyze - runs the pitch tracker of the Source Characterization Engine over a WAV file and
// writes one CSV row per hop (256 samples at 48 kHz, scaled with the sample rate), for analysing
// detectors on real recordings.
//
//   zpitch_analyze in.wav out.csv [--classic]
//
// Columns: time (s, the instant the estimate describes), f0 (Hz, 0 = unvoiced), voiced, confidence,
// voicedProbability, aperiodicity, periodDoubled, rmsDb.

#include "DSP/Analysis/PitchTracker.h"
#include "WavFile.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace zygote;
using namespace zygote::pitch;

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf (stderr, "usage: zpitch_analyze in.wav out.csv [--classic]\n");
        return 2;
    }
    tools::AudioData in;
    std::string error;
    if (! tools::readWav (argv[1], in, error) || in.numChannels() == 0)
    {
        std::fprintf (stderr, "read failed: %s\n", error.c_str());
        return 1;
    }
    std::vector<double> x ((std::size_t) in.numSamples(), 0.0);
    for (int c = 0; c < in.numChannels(); ++c)
        for (int i = 0; i < in.numSamples(); ++i)
            x[(std::size_t) i] += in.channels[(std::size_t) c][(std::size_t) i] / in.numChannels();
    PitchTracker t;
    t.prepare (in.sampleRate, 50.0, 2000.0);
    if (argc > 3 && std::string (argv[3]) == "--classic")
        t.setMode (PitchTracker::Mode::Classic);
    const int hop = std::max (32, (int) std::lround (256.0 * in.sampleRate / 48000.0));
    std::ofstream f (argv[2]);
    if (! f)
        return 1;
    f << "time,f0,voiced,confidence,voicedProbability,aperiodicity,periodDoubled,rmsDb\n";
    char line[256];
    for (std::size_t s = 0; s + (std::size_t) t.frameLength() <= x.size(); s += (std::size_t) hop)
    {
        const auto e = t.analyse (x.data() + s);
        std::snprintf (line, sizeof (line), "%.5f,%.3f,%d,%.4f,%.4f,%.4f,%d,%.2f\n", (double) (s + (std::size_t) t.analysisDelay()) / in.sampleRate,
                       e.f0Hz, e.voiced ? 1 : 0, e.confidence, e.voicedProbability, e.aperiodicity, e.periodDoubled ? 1 : 0, e.rmsDb);
        f << line;
    }
    return 0;
}
