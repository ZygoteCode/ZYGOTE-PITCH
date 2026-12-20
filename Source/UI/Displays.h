#pragma once

#include "DSP/ZIPTA/Telemetry.h"
#include "DSP/ZIPTA/ZiptaParameters.h"
#include "UI/Theme.h"

#include <array>

namespace zygote::ui
{
/** Formant monitor: input and output spectra on a log-frequency axis (40 Hz - 16 kHz), the input,
    output and target spectral envelopes and the tracked F1-F4 of input and output, drawn with an
    opacity that follows their confidence. Every curve comes from the ZIPTA monitor
    (pitch::MonitorSnapshot); the display only draws it. */
class SpectrumView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    SpectrumView();
    void setSnapshot (const pitch::MonitorSnapshot& s);
    void paint (juce::Graphics&) override;

private:
    float xFor (float hz, juce::Rectangle<float> r) const;
    float yFor (float db, juce::Rectangle<float> r) const;

    pitch::MonitorSnapshot snap;
    bool hasData = false;
    float topDb = 0.0f;
    std::array<float, pitch::MonitorSnapshot::kPoints> gridHz {};
};

/** Pitch monitor: scrolling history (about 10 s) of the input, target and output fundamental on a
    semitone axis that follows the target, with the latest readouts. */
class PitchView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    PitchView();
    void push (const pitch::MonitorSnapshot& s);
    void paint (juce::Graphics&) override;

private:
    struct Point
    {
        float in = 0.0f, target = 0.0f, out = 0.0f, confidence = 0.0f;
    };
    static constexpr int kCapacity = 240;
    std::array<Point, kCapacity> ring {};
    int writePos = 0, count = 0;
    pitch::MonitorSnapshot last;
    bool hasData = false;
    float centreMidi = 57.0f;
};

/** Artifact monitor: the seven technical indicators (each a separate measurement on the input and
    output, mapped to 0..1; none is a quality percentage), the risk estimate of the active
    configuration with its six factors, the engine blend and the active ZAIC strategies. Hovering a
    row explains what it measures. */
class ArtifactMonitor final : public juce::Component, public juce::TooltipClient
{
public:
    ArtifactMonitor();
    void setSnapshot (const pitch::MonitorSnapshot& s, pitch::IntegrityMode integrity);
    void paint (juce::Graphics&) override;
    juce::String getTooltip() override;

private:
    juce::Rectangle<float> indicatorArea() const;
    juce::Rectangle<float> sideArea() const;

    pitch::MonitorSnapshot snap;
    pitch::IntegrityMode integrity = pitch::IntegrityMode::Adaptive;
    bool hasData = false;
    std::array<float, pitch::kNumIndicators> shown {};
    float riskShown = 0.0f;
};

/** Names of the active ZAIC strategies (bit field of pitch::ZiptaProcessor::Strategy). */
juce::String strategyText (int strategies);

/** "A3 -12 ct" style note name of a frequency (empty for 0). */
juce::String noteName (float hz);

} // namespace zygote::ui
