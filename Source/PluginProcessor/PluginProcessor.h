#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Assistant/VoiceAssistant.h"
#include "Assistant/VoiceProfile.h"
#include "DSP/ZIPTA/ZiptaProcessor.h"
#include "Parameters/ParameterLayout.h"
#include "Presets/PresetManager.h"

#include <array>

namespace zygote
{
/** Lock-free meter values published by the audio thread once per block and read by the GUI.
    Peaks are accumulated maxima (raised with compare-exchange, read-and-cleared by the GUI);
    the other fields hold the latest value. */
struct MeterState
{
    std::atomic<float> inputPeak[2] {}, outputPeak[2] {};
    std::atomic<float> inputRmsDb { -120.0f }, outputRmsDb { -120.0f };
    std::atomic<float> midiOffset { 0.0f };
    std::atomic<int> midiNote { -1 };   // the key FIXED NOTE follows, -1 = none
    std::atomic<int> numChannels { 2 };

    static void raise (std::atomic<float>& a, float v) noexcept
    {
        float current = a.load (std::memory_order_relaxed);
        while (v > current && ! a.compare_exchange_weak (current, v, std::memory_order_relaxed)) {}
    }
    static float take (std::atomic<float>& a) noexcept { return a.exchange (0.0f, std::memory_order_relaxed); }
};

/** ZYGOTE PITCH audio processor (JUCE side).

    All signal processing lives in the JUCE-independent zpitch_dsp library; this class adapts
    host callbacks, parameters, MIDI, transport, state and meters to it. */
class ZygotePitchProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    ZygotePitchProcessor();
    ~ZygotePitchProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    //==============================================================================
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "ZYGOTE PITCH"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    /** The overlap-add engines keep producing output for up to one analysis frame after the
        input stops (8192 samples at 48 kHz in the Offline Master profile). */
    double getTailLengthSeconds() const override { return 0.2; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return state; }
    const MeterState& getMeters() const noexcept { return meters; }
    /** GUI thread (single reader): latest analysis snapshot of the ZIPTA monitor. */
    bool readMonitor (pitch::MonitorSnapshot& out) noexcept { return zipta.readMonitor (out); }

    /** Created on first use, on the message thread (it reads preset files). */
    presets::PresetManager& getPresetManager();

    /** A/B comparison (message thread). Selecting the other slot stores the current settings in
        the active slot and recalls the other one (the first visit to B starts from A). */
    [[nodiscard]] int getAbSlot() const noexcept { return abSlot; }
    void selectAbSlot (int slot);
    void copyCurrentToOtherSlot();

    /** Latency the current parameters imply at the current sample rate (samples). */
    [[nodiscard]] int computeLatency() const noexcept;
    [[nodiscard]] double getCurrentSampleRate() const noexcept { return sampleRateHz; }

    /** The voice on the track (VOICE PRINT): saved with the session, in no preset and in no A/B slot. */
    [[nodiscard]] assist::VoiceProfile getVoice() const;
    void setVoice (const assist::VoiceProfile& voice);
    /** Recording of a voice and TASTE (message thread). */
    assist::VoiceAssistant& getAssistant() noexcept { return assistant; }

protected:
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

private:
    juce::AudioProcessorEditor* createEditor() override;
    void timerCallback() override;
    void runBlock (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, bool forceBypass) noexcept;
    void handleMidi (const juce::MidiMessage& m, double bendRange) noexcept;
    [[nodiscard]] double midiOffsetFor (params::MidiMode mode) const noexcept;
    void applyParameterTree (const juce::ValueTree& tree);
    [[nodiscard]] params::PluginParameters presentParameters() const noexcept;

    juce::AudioProcessorValueTreeState state;
    params::ParameterReader reader;
    pitch::ZiptaProcessor zipta;
    MeterState meters;
    juce::AudioParameterBool* bypassParameter = nullptr;
    std::unique_ptr<presets::PresetManager> presetManager;
    double sampleRateHz = 48000.0;

    // MIDI state (audio thread only).
    std::array<int, 32> heldNotes {};
    int heldCount = 0;
    bool legato = false; // the note in use came, or came back, while another key was down
    int bendValue = 8192;
    double bendSemis = 0.0;

    juce::CriticalSection voiceLock; // hosts may restore a session from any thread; never taken on the audio thread
    assist::VoiceProfile voice;
    assist::VoiceAssistant assistant;

    // A/B slots (message thread only).
    std::array<juce::ValueTree, 2> abSlots;
    int abSlot = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZygotePitchProcessor)
};

} // namespace zygote
