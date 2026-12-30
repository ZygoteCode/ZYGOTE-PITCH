#pragma once

#include "DSP/Voice/VoiceModel.h"

#include <vector>

namespace zygote::pitch
{
/** The print of a recorded take of sung vowels: the engine itself reads its harmonics (the mean of the channels), and what
    it calls one steady voice is learned from. Offline; a fraction of a second for ten seconds of sound. */
[[nodiscard]] VoicePrint learnVoice (const std::vector<float>* channels, int numChannels, int numSamples, double sampleRate);
} // namespace zygote::pitch
