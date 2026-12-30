#include "UI/AssistantPanel.h"

#include "UI/Displays.h"

namespace zygote::ui
{
using assist::VoiceAssistant;
using Stage = VoiceAssistant::Stage;

namespace
{
    constexpr const char* kLetters[VoiceAssistant::kVowels] = { "A", "E", "I", "O", "U" };
    constexpr const char* kSounds[VoiceAssistant::kVowels] = { "as in father", "as in bed", "as in see", "as in more", "as in food" };
    const juce::String kDash (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
    const juce::String kArrow (juce::CharPointer_UTF8 ("  \xe2\x86\x92  "));

    juce::String percent (double v) { return juce::String (juce::roundToInt (100.0 * v)) + " %"; }
    juce::String offset (double v, const char* unit) { return (v > 0.0 ? "+" : "") + juce::String (std::abs (v) < 0.005 ? 0.0 : v, 2) + unit; }
} // namespace

void AssistantPanel::Tile::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const auto edge = playing ? colours::accent : colours::panelEdge;
    g.setColour ((playing ? colours::accent.withAlpha (0.16f) : colours::panelRaised).brighter (over && ! down ? 0.06f : 0.0f));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (r, 8.0f, playing ? 2.0f : 1.0f);
    if (hasKeyboardFocus (true))
        g.drawRoundedRectangle (r.reduced (3.0f), 6.0f, 1.0f);
    g.setColour (playing ? colours::textPrimary : colours::textSecondary);
    g.setFont (displayFont (juce::jmin (46.0f, r.getHeight() * (caption.length() > 1 ? 0.26f : 0.42f))));
    g.drawText (caption, r.withTrimmedBottom (r.getHeight() * 0.28f), juce::Justification::centred);
    g.setColour (colours::textMuted);
    g.setFont (font (12.0f));
    g.drawText (playing ? "playing" : note, r.withTrimmedTop (r.getHeight() * 0.64f).withTrimmedBottom (10.0f), juce::Justification::centredTop);
    const auto bar = r.reduced (14.0f, 0.0f).removeFromBottom (13.0f).withHeight (3.0f);
    g.setColour (colours::panelEdge);
    g.fillRect (bar);
    if (playing)
    {
        g.setColour (colours::accent);
        g.fillRect (bar.withWidth (bar.getWidth() * position));
    }
}

AssistantPanel::AssistantPanel (VoiceAssistant& a) : assistant (a)
{
    setTitle ("Voice assistant");
    setOpaque (false);
    addAndMakeVisible (close);
    close.onClick = [this] { assistant.cancel(); refresh(); };
    const char* const texts[5] = { "A MUCH BETTER", "A BETTER", "NO DIFFERENCE", "B BETTER", "B MUCH BETTER" };
    for (int i = 0; i < 5; ++i)
    {
        answers[(std::size_t) i].setButtonText (texts[i]);
        answers[(std::size_t) i].onClick = [this, i] { assistant.answer ((pitch::TasteTest::Answer) i); refresh(); };
        addChildComponent (answers[(std::size_t) i]);
    }
    for (int i = 0; i < 3; ++i)
    {
        buttons[(std::size_t) i].onClick = [this, i] { act (i); refresh(); };
        addChildComponent (buttons[(std::size_t) i]);
    }
    for (int i = 0; i < 2; ++i)
    {
        tiles[(std::size_t) i].note = "click to listen";
        tiles[(std::size_t) i].onClick = [this, i] { assistant.listenTo (i); refresh(); };
        addChildComponent (tiles[(std::size_t) i]);
    }
    setLabels();
}

void AssistantPanel::act (int button)
{
    switch (assistant.stage())
    {
        case Stage::VoiceLearned:
            if (button == 0) assistant.cancel();
            else if (button == 1) { if (onSaveVoice) onSaveVoice(); }
            else assistant.recordVoice();
            break;
        case Stage::Ask:
            if (button == 0) assistant.back();
            else assistant.finish();
            break;
        case Stage::Decide:
            if (button == 0) assistant.keep();
            else assistant.cancel();
            break;
        case Stage::Failed:
        case Stage::Idle:
        case Stage::RecordVoice:
        case Stage::LearnVoice:
        case Stage::CapturePhrase:
        case Stage::Prepare:
            break;
    }
}

void AssistantPanel::setLabels()
{
    const auto s = assistant.stage();
    const auto set = [this] (int i, const char* text) {
        buttons[(std::size_t) i].setButtonText (text);
        buttons[(std::size_t) i].setVisible (text[0] != 0);
    };
    set (0, s == Stage::VoiceLearned ? "DONE" : (s == Stage::Ask ? "BACK" : (s == Stage::Decide ? "KEEP" : "")));
    set (1, s == Stage::VoiceLearned ? "SAVE VOICE..." : (s == Stage::Ask ? "FINISH NOW" : (s == Stage::Decide ? "DISCARD" : "")));
    set (2, s == Stage::VoiceLearned ? "RECORD AGAIN" : "");
    const bool compares = s == Stage::Ask || s == Stage::Decide;
    for (auto& t : tiles)
        t.setVisible (compares);
    tiles[0].caption = s == Stage::Decide ? "BEFORE" : "A";
    tiles[1].caption = s == Stage::Decide ? "AFTER" : "B";
    for (int i = 0; i < 2; ++i)
        tiles[(std::size_t) i].setTitle ("Listen to " + tiles[(std::size_t) i].caption);
    for (auto& a : answers)
        a.setVisible (s == Stage::Ask);
    close.setButtonText (s == Stage::Failed || s == Stage::VoiceLearned ? "CLOSE" : "CANCEL");
}

void AssistantPanel::refresh()
{
    const auto s = assistant.stage();
    if (s != shown || question != assistant.question())
    {
        shown = s;
        question = assistant.question();
        setLabels();
        resized();
    }
    buttons[0].setEnabled (s != Stage::Ask || assistant.mayGoBack());
    buttons[1].setEnabled (s != Stage::Ask || assistant.mayFinish());
    for (int i = 0; i < 2; ++i)
    {
        auto& t = tiles[(std::size_t) i];
        t.playing = assistant.listeningTo() == i;
        t.position = assistant.playPosition();
        if (t.isVisible())
            t.repaint();
    }
    if (++tick % 3 == 0 && isVisible())
        repaint();
}

void AssistantPanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    title = r.removeFromTop (juce::jlimit (22, 32, r.getHeight() / 10));
    close.setBounds (title.removeFromRight (96));
    r.removeFromTop (8);
    const int h = juce::jlimit (26, 36, r.getHeight() / 9);
    auto foot = r.removeFromBottom (h);
    int visible = 0;
    for (auto& b : buttons)
        visible += b.isVisible() ? 1 : 0;
    const int bw = juce::jmin (170, foot.getWidth() / 4);
    auto row = foot.withSizeKeepingCentre (juce::jmax (1, visible * bw + (visible - 1) * 10), h);
    for (auto& b : buttons)
        if (b.isVisible())
        {
            b.setBounds (row.removeFromLeft (bw));
            row.removeFromLeft (10);
        }
    r.removeFromBottom (10);
    strip = shown == Stage::RecordVoice ? foot : juce::Rectangle<int>();
    if (shown == Stage::Ask)
    {
        auto line = r.removeFromBottom (h);
        const int w = (line.getWidth() - 4 * 8) / 5;
        for (auto& a : answers)
        {
            a.setBounds (line.removeFromLeft (w));
            line.removeFromLeft (8);
        }
        r.removeFromBottom (12);
    }
    if (shown == Stage::Ask || shown == Stage::Decide)
    {
        auto pair = r;
        if (shown == Stage::Decide)
            r = pair.removeFromRight (pair.getWidth() * 2 / 5).withTrimmedLeft (24);
        else
            r = pair.removeFromTop (juce::jmin (34, pair.getHeight() / 4));
        const int w = (pair.getWidth() - 14) / 2;
        const int th = juce::jmin (pair.getHeight(), 150);
        pair = pair.withSizeKeepingCentre (pair.getWidth(), th);
        tiles[0].setBounds (pair.removeFromLeft (w));
        tiles[1].setBounds (pair.removeFromRight (w));
    }
    body = r;
}

juce::String AssistantPanel::knobText() const
{
    const auto &a = assistant.before(), b = assistant.after();
    juce::String t;
    const auto line = [&t] (const char* name, const juce::String& x, const juce::String& y) { t << name << "   " << x << (x == y ? juce::String ("  (unchanged)") : kArrow + y) << "\n"; };
    line ("PRESERVE", percent (a.preserve), percent (b.preserve));
    line ("FORMANT", offset (a.formant, " st"), offset (b.formant, " st"));
    line ("TILT", offset (a.tilt, " dB/oct"), offset (b.tilt, " dB/oct"));
    line ("INTENSITY", percent (a.intensity), percent (b.intensity));
    return t.trimEnd();
}

void AssistantPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), 6.0f);
    const auto s = assistant.stage();
    const bool voice = s == Stage::RecordVoice || s == Stage::LearnVoice || s == Stage::VoiceLearned;
    g.setColour (colours::textPrimary);
    g.setFont (displayFont ((float) title.getHeight() * 0.62f));
    juce::String head = voice ? "VOICE PRINT" : (s == Stage::Failed ? "VOICE ASSISTANT" : "TASTE");
    if (s == Stage::Ask || s == Stage::Prepare)
        head << "   " << juce::String (juce::jmin (question, pitch::TasteTest::kQuestions)) << " of " << pitch::TasteTest::kQuestions;
    g.drawText (head, title, juce::Justification::centredLeft);

    const float size = juce::jlimit (13.0f, 17.0f, (float) getHeight() / 21.0f);
    auto r = body;
    const auto say = [&] (const juce::String& t, float height, juce::Colour c, int lines = 1, bool bold = false) {
        g.setColour (c);
        g.setFont (font (height, bold));
        g.drawFittedText (t, r.removeFromTop (juce::roundToInt (height * 1.35f * (float) lines)), juce::Justification::centredTop, lines, 0.85f);
    };
    const bool waiting = assistant.hostSilent() && (s == Stage::RecordVoice || s == Stage::CapturePhrase || s == Stage::Ask || s == Stage::Decide);
    const juce::String asleep = "Nothing reaches the plug-in: press play in your host, or switch input monitoring on.";

    switch (s)
    {
        case Stage::RecordVoice:
        {
            const int current = juce::jmin (assistant.vowel(), VoiceAssistant::kVowels - 1);
            const int d = juce::jlimit (36, 84, juce::jmin (r.getHeight() * 2 / 5, r.getWidth() / 8)), gap = d / 3;
            auto row = r.removeFromTop (d + 8).withSizeKeepingCentre (VoiceAssistant::kVowels * d + (VoiceAssistant::kVowels - 1) * gap, d + 8);
            for (int i = 0; i < VoiceAssistant::kVowels; ++i)
            {
                const auto c = row.removeFromLeft (d).withSizeKeepingCentre (d, d).toFloat().reduced (4.0f);
                row.removeFromLeft (gap);
                const float done = i < current ? 1.0f : (i == current ? assistant.vowelProgress() : 0.0f);
                g.setColour (i == current ? colours::panelRaised.brighter (0.1f) : colours::panelRaised);
                g.fillEllipse (c);
                juce::Path ring;
                ring.addCentredArc (c.getCentreX(), c.getCentreY(), c.getWidth() * 0.5f, c.getHeight() * 0.5f, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
                g.setColour (colours::panelEdge);
                g.strokePath (ring, juce::PathStrokeType (3.0f));
                ring.clear();
                ring.addCentredArc (c.getCentreX(), c.getCentreY(), c.getWidth() * 0.5f, c.getHeight() * 0.5f, 0.0f, 0.0f, juce::MathConstants<float>::twoPi * done, true);
                g.setColour (colours::identity);
                g.strokePath (ring, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (i == current ? colours::textPrimary : (i < current ? colours::identity : colours::textMuted));
                g.setFont (displayFont (c.getHeight() * 0.5f));
                g.drawText (kLetters[i], c, juce::Justification::centred);
            }
            r.removeFromTop (juce::roundToInt (size * 0.7f));
            say ("Sing " + juce::String (kLetters[current]) + ", " + kSounds[current] + ", and slide up an octave and back down.", size * 1.25f, colours::textPrimary, 1, true);
            r.removeFromTop (3);
            say (waiting ? asleep : juce::String ("Only singing counts: breathe whenever you like. You hear yourself untouched. Use the dry microphone, one voice, no effects before this plug-in."),
                 size, waiting ? colours::warning : colours::textSecondary, 2);
            // What the harmonics have swept so far: an octave leaves no gap.
            auto line = strip.toFloat().withTrimmedTop ((float) strip.getHeight() * 0.35f);
            const auto label = strip.withHeight (juce::roundToInt ((float) strip.getHeight() * 0.35f)).translated (0, -4);
            g.setFont (font (11.0f));
            g.setColour (colours::textMuted);
            g.drawText ("Frequencies heard, 80 Hz " + kDash + " 9 kHz", label, juce::Justification::centredLeft);
            const float f0 = assistant.pitchNow();
            g.drawText (f0 > 0.0f ? noteName (f0) : juce::String(), label, juce::Justification::centredRight);
            const auto& swept = assistant.covered();
            const float w = line.getWidth() / (float) swept.size();
            for (std::size_t i = 0; i < swept.size(); ++i)
            {
                g.setColour (swept[i] ? colours::identity.withAlpha (0.8f) : colours::panelRaised);
                g.fillRect (juce::Rectangle<float> (line.getX() + (float) i * w, line.getY(), juce::jmax (1.0f, w - 1.0f), line.getHeight()));
            }
            break;
        }
        case Stage::LearnVoice:
            r.removeFromTop (r.getHeight() / 3);
            say ("Learning your voice" + juce::String::repeatedString (".", 1 + (tick / 15) % 3), size * 1.4f, colours::textPrimary, 1, true);
            break;
        case Stage::VoiceLearned:
            r.removeFromTop (r.getHeight() / 5);
            say ("The plug-in knows your voice now.", size * 1.5f, colours::identity, 1, true);
            r.removeFromTop (6);
            say ("VOICE PRINT is at 100 %. It fills in what lies between the harmonics of the notes you sing, most of all for high notes and large shifts down. "
                 "It is saved with this session; save it as a file to use it in others.", size, colours::textSecondary, 3);
            break;
        case Stage::CapturePhrase:
        {
            r.removeFromTop (r.getHeight() / 5);
            say ("Play or sing the part you are working on.", size * 1.4f, colours::textPrimary, 1, true);
            r.removeFromTop (6);
            say (waiting ? asleep : juce::String ("Six seconds of it are compared with themselves in eight pairs. Set PITCH first: taste depends on the shift."),
                 size, waiting ? colours::warning : colours::textSecondary, 2);
            r.removeFromTop (12);
            const auto bar = r.removeFromTop (8).withSizeKeepingCentre (juce::jmin (420, r.getWidth()), 8).toFloat();
            g.setColour (colours::panelRaised);
            g.fillRoundedRectangle (bar, 4.0f);
            g.setColour (colours::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * assistant.phraseProgress()), 4.0f);
            break;
        }
        case Stage::Prepare:
            r.removeFromTop (r.getHeight() / 3);
            say ("Preparing the next pair" + juce::String::repeatedString (".", 1 + (tick / 15) % 3), size * 1.3f, colours::textSecondary);
            break;
        case Stage::Ask:
            say (waiting ? asleep : juce::String ("Switch between A and B as often as you like. Which one is more like the voice you want?"), size, waiting ? colours::warning : colours::textSecondary);
            break;
        case Stage::Decide:
            g.setColour (colours::textPrimary);
            g.setFont (font (size * 1.1f, true));
            g.drawText ("What you liked", r.removeFromTop (juce::roundToInt (size * 1.7f)), juce::Justification::centredLeft);
            g.setColour (waiting ? colours::warning : colours::textSecondary);
            g.setFont (font (size));
            g.drawFittedText (waiting ? asleep : knobText(), r, juce::Justification::topLeft, 6, 0.85f);
            break;
        case Stage::Failed:
            r.removeFromTop (r.getHeight() / 4);
            say (assistant.message(), size * 1.15f, colours::warning, 4);
            break;
        case Stage::Idle:
            break;
    }
}
} // namespace zygote::ui
