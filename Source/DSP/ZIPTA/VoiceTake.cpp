#include "DSP/ZIPTA/VoiceTake.h"

#include "DSP/ZIPTA/ZiptaProcessor.h"

#include <algorithm>
#include <memory>

namespace zygote::pitch
{
VoicePrint learnVoice (const std::vector<float>* channels, int numChannels, int numSamples, double sampleRate)
{
    constexpr double kEvery = 0.020; // seconds between the frames that are looked at
    if (channels == nullptr || numChannels < 1 || numSamples < 1)
        return {};
    VoiceLearner learner;
    const auto engine = std::make_unique<ZiptaProcessor>();
    ZiptaParameters p;         // Vocal, Balanced: the frames the model was made from
    p.pitchSemitones = -5.0;   // any transposition with the formants held makes the engine read the harmonics
    engine->setParameters (p);
    engine->prepare (sampleRate, 512, 1);
    double next = 0.0, last = -1.0;
    engine->setHarmonicTap ([&] (const SpectralShifter::HarmonicFrame& f) {
        const double t = (double) f.time / sampleRate;
        if (! f.whole || t < next)
            return;
        learner.add (f.level, f.count, f.f0Hz, last >= 0.0 ? std::min (t - last, 2.0 * kEvery) : kEvery);
        last = t;
        next = t + kEvery - 1.0e-9;
    });
    std::vector<float> block (512);
    const int tail = engine->getLatencySamples() + 512;
    for (int at = 0; at < numSamples + tail; at += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            float x = 0.0f;
            for (int c = 0; c < numChannels && at + i < numSamples; ++c)
                x += channels[c][(std::size_t) (at + i)];
            block[(std::size_t) i] = x / (float) numChannels;
        }
        float* ptr[1] = { block.data() };
        engine->process (ptr, 1, 512);
    }
    return learner.learn();
}
} // namespace zygote::pitch
