#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "UI/AssistantPanel.h"
#include "UI/Controls.h"
#include "UI/Displays.h"
#include "UI/Meters.h"
#include "UI/PresetBar.h"
#include "UI/ZygoteLookAndFeel.h"

#include <array>
#include <memory>

namespace zygote
{
class ZygotePitchProcessor;

/** ZYGOTE PITCH editor: meters, formant / pitch / artifact monitors fed by the ZIPTA monitor,
    the main pitch and formant controls and a collapsible advanced section with six pages
    (identity, formants, voice, note, modulation, engine). A guided panel covers the monitors while a voice is recorded or
    TASTE asks its questions. Reads meters and monitor snapshots lock-free at 50 Hz. */
class ZygotePitchEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ZygotePitchEditor (ZygotePitchProcessor&);
    ~ZygotePitchEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Pulls meters and monitor snapshots from the processor (called by the 50 Hz timer; public
        so the offline UI snapshot tool can drive it deterministically). */
    void refreshFromProcessor();

    enum class Page
    {
        Identity = 0,
        Formants,
        Voice,
        Note,
        Modulation,
        Engine
    };
    void showPage (Page page);

private:
    void timerCallback() override { refreshFromProcessor(); }
    void setAdvancedVisible (bool visible);
    void updatePageVisibility();
    void updateAbButtons();
    void updateReadouts();
    void layoutIdentityPage (juce::Rectangle<int> area);
    void layoutFormantsPage (juce::Rectangle<int> area);
    void layoutVoicePage (juce::Rectangle<int> area);
    void layoutNotePage (juce::Rectangle<int> area);
    void showVoiceMenu();
    void saveVoiceAs();
    void updateVoiceReadout();
    void layoutModulationPage (juce::Rectangle<int> area);
    void layoutEnginePage (juce::Rectangle<int> area);

    ZygotePitchProcessor& processor;
    ui::ZygoteLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };

    ui::ModeSelector modeSelector;
    ui::PresetBar presetBar;
    ui::LevelMeter inputMeter { "IN", ui::LevelMeter::Kind::Level };
    ui::LevelMeter outputMeter { "OUT", ui::LevelMeter::Kind::Level };
    ui::SpectrumView spectrumView;
    ui::PitchView pitchView;
    ui::ArtifactMonitor artifactMonitor;

    // Main row.
    ui::Knob pitch, fine, formant, preserve, mix, output;
    ui::Toggle link, bypass, autoLevel;
    ui::ChoiceBox quality, engine;
    juce::Label latencyLabel;
    juce::TextButton qualitySuggestion { "USE HIGH QUALITY" };

    // Identity page.
    ui::Knob transient, consonants, breath, brightness, smoothness, intensity, tilt;
    juce::Label identityHint;
    // Formants page.
    std::array<std::unique_ptr<ui::Knob>, 4> formantShift, formantGain;
    juce::Label formantReadout;
    // Voice page.
    ui::Knob voicePrint, breathPulse;
    juce::TextButton recordVoice { "RECORD MY VOICE" }, voiceMenu { "VOICES" }, taste { "TASTE TEST" }, undoTaste { "UNDO" };
    juce::Label voiceName, tasteHint, voiceHint;
    ui::AssistantPanel assistantPanel;
    bool guided = false; // the assistant is at work: its panel is shown instead of the monitors
    // Note page.
    ui::Toggle fixedNote, glide, glideLegato;
    ui::Knob note, fixedAmount, glideTime;
    juce::Label noteHint;
    // Modulation page.
    ui::Knob lfoRate, lfoPitch, lfoFormant, bendRange;
    ui::Toggle lfoSync;
    ui::ChoiceBox lfoDivision, midiMode;
    juce::Label modulationHint;
    // Engine page.
    ui::ChoiceBox stereo, integrity;
    juce::TextButton applyRecommended { "APPLY RECOMMENDED ENGINE" };
    juce::Label engineStatus;

    juce::TextButton aButton { "A" }, bButton { "B" }, copyButton { "A > B" };
    juce::TextButton advancedButton { "ADVANCED" };
    juce::TextButton pageIdentity { "IDENTITY" }, pageFormants { "FORMANTS" }, pageVoice { "VOICE" }, pageNote { "NOTE" }, pageModulation { "MODULATION" }, pageEngine { "ENGINE" };
    bool advancedVisible = true;
    Page page = Page::Identity;

    pitch::MonitorSnapshot snapshot;
    bool haveSnapshot = false;
    int refreshCounter = 0;
    juce::Rectangle<int> headerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZygotePitchEditor)
};

} // namespace zygote
