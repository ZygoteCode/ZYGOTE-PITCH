#include "UI/Controls.h"

namespace zygote::ui
{
Knob::Knob (juce::AudioProcessorValueTreeState& state, const char* parameterId, const juce::String& name,
            juce::Colour accent, const juce::String& tooltip)
{
    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);

    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setTooltip (tooltip);
    slider.setTitle (name);
    slider.setDescription (tooltip);
    slider.setWantsKeyboardFocus (true);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityModeParameters (0.8, 1, 0.05, true, juce::ModifierKeys::shiftModifier);
    addAndMakeVisible (slider);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterId, slider);
    if (auto* p = state.getParameter (parameterId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (juce::jlimit (14, 20, r.getHeight() / 7)));
    slider.setBounds (r);
}

//==================================================================================================
Toggle::Toggle (juce::AudioProcessorValueTreeState& state, const char* parameterId, const juce::String& text,
                const juce::String& tooltip)
{
    button.setButtonText (text);
    button.setTooltip (tooltip);
    button.setTitle (text);
    button.setDescription (tooltip);
    addAndMakeVisible (button);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, parameterId, button);
}

//==================================================================================================
ChoiceBox::ChoiceBox (juce::AudioProcessorValueTreeState& state, const char* parameterId, const juce::String& caption,
                      const juce::String& tooltip, bool captionOnLeft)
    : captionLeft (captionOnLeft)
{
    label.setText (caption.toUpperCase(), juce::dontSendNotification);
    label.setJustificationType (captionOnLeft ? juce::Justification::centredRight : juce::Justification::centred);
    label.setInterceptsMouseClicks (false, false);
    label.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (label);
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (parameterId)))
        combo.addItemList (choice->choices, 1);
    combo.setTooltip (tooltip);
    combo.setTitle (caption);
    combo.setDescription (tooltip);
    combo.setWantsKeyboardFocus (true);
    addAndMakeVisible (combo);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, parameterId, combo);
}

void ChoiceBox::resized()
{
    auto r = getLocalBounds();
    if (captionLeft)
    {
        label.setBounds (r.removeFromLeft (juce::jmin (r.getWidth() / 2, juce::roundToInt (label.getFont().getHeight() * 6.0f))));
        r.removeFromLeft (6);
        combo.setBounds (r);
    }
    else
    {
        label.setBounds (r.removeFromTop (juce::jlimit (14, 20, r.getHeight() / 3)));
        combo.setBounds (r.withSizeKeepingCentre (r.getWidth() - 4, juce::jmin (26, r.getHeight())));
    }
}

//==================================================================================================
ModeSelector::ModeSelector (juce::AudioProcessorValueTreeState& s, const char* parameterId,
                            std::function<void (int)> onLoadRecommended)
    : state (s), loadRecommended (std::move (onLoadRecommended))
{
    parameter = state.getParameter (parameterId);
    jassert (parameter != nullptr);
    setTitle ("Operating mode");

    const auto names = dynamic_cast<juce::AudioParameterChoice*> (parameter)->choices;
    for (int i = 0; i < names.size(); ++i)
    {
        // Two-word names show their first word on the button ("Transient Preserve" -> TRANSIENT);
        // the tooltip and the accessible title keep the full name.
        auto* b = buttons.add (new juce::TextButton (names[i].upToFirstOccurrenceOf (" ", false, false).toUpperCase()));
        b->setClickingTogglesState (false);
        b->setTooltip ("Click: switch to " + names[i] + " and load its recommended settings.\n"
                       "Ctrl+click: switch the processing strategy only, keeping your settings.");
        b->setTitle (names[i] + " mode");
        b->setWantsKeyboardFocus (true);
        b->onClick = [this, i] {
            const auto mods = juce::ModifierKeys::getCurrentModifiers();
            select (i, ! (mods.isCommandDown() || mods.isCtrlDown()));
        };
        addAndMakeVisible (b);
    }

    attachment = std::make_unique<juce::ParameterAttachment> (*parameter, [this] (float v) { refresh (juce::roundToInt (v)); });
    attachment->sendInitialUpdate();
}

void ModeSelector::select (int index, bool load)
{
    attachment->setValueAsCompleteGesture ((float) index);
    if (load && loadRecommended)
        loadRecommended (index);
}

void ModeSelector::refresh (int index)
{
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == index, juce::dontSendNotification);
}

void ModeSelector::resized()
{
    auto r = getLocalBounds();
    const int n = buttons.size();
    const int gap = 6;
    const int w = (r.getWidth() - gap * (n - 1)) / juce::jmax (1, n);
    for (int i = 0; i < n; ++i)
        buttons[i]->setBounds (r.getX() + i * (w + gap), r.getY(), i == n - 1 ? r.getRight() - (r.getX() + i * (w + gap)) : w, r.getHeight());
}

//==================================================================================================
void askForText (juce::Component& owner, const juce::String& title, const juce::String& prompt, const juce::String& initial,
                 std::function<void (juce::String)> onOk)
{
    auto* w = new juce::AlertWindow (title, prompt, juce::MessageBoxIconType::NoIcon, &owner);
    w->addTextEditor ("text", initial);
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<juce::Component> alive (&owner);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, alive, onOk = std::move (onOk)] (int result) {
        const auto text = w->getTextEditorContents ("text").trim();
        if (result == 1 && alive != nullptr && text.isNotEmpty())
            onOk (text);
    }), true);
}

void showProblem (juce::Component& owner, const juce::String& title, const juce::String& message)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle (title)
                                      .withMessage (message)
                                      .withButton ("OK", 1)
                                      .withAssociatedComponent (&owner),
                                  nullptr);
}

} // namespace zygote::ui
