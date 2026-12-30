#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include "DSP/Voice/VoiceModel.h"

#include <vector>

namespace zygote::assist
{
/** The voice on the track: a print with a name. It is saved with the session and, on request, as a file in
    Documents/ZYGOTE PITCH/Voices, so that the same singer need not record it twice.

    { "schema": "zygote-pitch-voice", "schemaVersion": 1, "model": 1, "name": "...", "seconds": 10.2, "lowHz": 131.0,
      "highHz": 330.0, "shift": "<base64: 25 x 96 little-endian int16, 0.01 dB>" }

    It holds the shape of a vocal tract (how loud the overtones of vowels are), no recording. */
struct VoiceProfile
{
    juce::String name;
    pitch::VoicePrint print;

    static constexpr const char* kTreeType = "VOICE";
    static constexpr const char* kSchemaName = "zygote-pitch-voice";
    static constexpr int kSchemaVersion = 1;
    static constexpr int kModel = 1; // of the tables in VoiceModelData.inc: a print fits only the model it was made with

    [[nodiscard]] juce::ValueTree toTree() const;
    /** The general voice when the tree holds none that can be used. */
    static VoiceProfile fromTree (const juce::ValueTree& tree);
    [[nodiscard]] juce::String toJson() const;
    static juce::Result fromJson (const juce::String& text, VoiceProfile& out);
};

juce::File voiceDirectory();
std::vector<juce::File> savedVoices();
juce::Result saveVoice (const VoiceProfile& voice);
} // namespace zygote::assist
