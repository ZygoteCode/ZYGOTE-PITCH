#pragma once

#include "Assistant/VoiceAssistant.h"
#include "UI/Theme.h"

#include <array>
#include <functional>
#include <memory>

namespace zygote::ui
{
/** The guided part of the VOICE page. It lies over the monitors while a voice is being recorded or TASTE asks its questions
    (assist::VoiceAssistant::Stage), and shows nothing of its own invention: progress, pitch and the frequencies already heard
    come from the assistant. */
class AssistantPanel final : public juce::Component
{
public:
    explicit AssistantPanel (assist::VoiceAssistant& assistant);

    /** Follows the assistant; called by the editor's timer. */
    void refresh();
    void resized() override;
    void paint (juce::Graphics&) override;

    std::function<void()> onSaveVoice;

private:
    /** One of the two versions: a click plays it. */
    class Tile final : public juce::Button
    {
    public:
        Tile() : Button ({}) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        juce::String caption, note;
        bool playing = false;
        float position = 0.0f;
    };

    void act (int button);
    void setLabels();
    [[nodiscard]] juce::String knobText() const;

    assist::VoiceAssistant& assistant;
    assist::VoiceAssistant::Stage shown = assist::VoiceAssistant::Stage::Idle;
    int question = 0;
    juce::TextButton close { "CANCEL" };
    std::array<juce::TextButton, 5> answers;
    std::array<juce::TextButton, 3> buttons; // what they do depends on the stage
    std::array<Tile, 2> tiles;
    juce::Rectangle<int> title, body, strip;
    int tick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AssistantPanel)
};
} // namespace zygote::ui
