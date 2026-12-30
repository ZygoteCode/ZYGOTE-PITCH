#include "PluginEditor/PluginEditor.h"

#include "Parameters/ParameterLayout.h"
#include "PluginProcessor/PluginProcessor.h"

namespace zygote
{
namespace
{
    using namespace params;
    namespace c = ui::colours;
    namespace zp = zygote::pitch;

    juce::String formantShiftTip (int i)
    {
        return "Moves only formant F" + juce::String (i + 1) + " (semitones), after preservation, within its neighbours. "
               "The amount is scaled by the tracker's confidence, so an uncertain formant is left closer to its place.";
    }
    juce::String formantGainTip (int i)
    {
        return "Boosts or cuts formant F" + juce::String (i + 1) + " (dB) with a bump as wide as its measured bandwidth, "
               "scaled by the tracker's confidence.";
    }
    const char* const kShiftNames[4] = { "F1 Shift", "F2 Shift", "F3 Shift", "F4 Shift" };
    const char* const kGainNames[4] = { "F1 Gain", "F2 Gain", "F3 Gain", "F4 Gain" };

    void setupHint (juce::Label& l)
    {
        l.setJustificationType (juce::Justification::centredLeft);
        l.setColour (juce::Label::textColourId, c::textSecondary);
        l.setMinimumHorizontalScale (0.75f);
    }
} // namespace

ZygotePitchEditor::ZygotePitchEditor (ZygotePitchProcessor& p)
    : AudioProcessorEditor (p),
      processor (p),
      modeSelector (p.getValueTreeState(), id::mode,
                    [this] (int m) { applyModeDefaults (processor.getValueTreeState(), (zp::ProcessingMode) m); }),
      presetBar (p.getPresetManager(), p.getValueTreeState()),
      pitch (p.getValueTreeState(), id::pitch, "Pitch", c::pitch,
             "Transposition in semitones (-24 to +24). Added to Fine, MIDI and the LFO. Double-click to reset."),
      fine (p.getValueTreeState(), id::fine, "Fine", c::pitch, "Fine transposition in cents."),
      formant (p.getValueTreeState(), id::formant, "Formant", c::formant,
               "Moves the spectral envelope (the vowel resonances) in semitones, independently of the pitch: "
               "positive values sound smaller or brighter, negative values larger or darker. With LINK on it is an "
               "offset from the pitch shift."),
      preserve (p.getValueTreeState(), id::preserve, "Preserve", c::identity,
                "How much of the original formant positions survives a pitch shift. 100 %: the vowel envelope stays "
                "in place (natural voice). 0 %: the formants move with the pitch (resampling character). In between "
                "they follow partly, which often sounds more natural for large shifts."),
      mix (p.getValueTreeState(), id::mix, "Mix", c::metalLight,
           "Dry/wet balance. The dry signal is delayed by the same latency, so the mix is time-aligned."),
      output (p.getValueTreeState(), id::output, "Output", c::metalLight, "Gain after processing and mix."),
      link (p.getValueTreeState(), id::link, "LINK",
            "Formants follow the pitch shift (including MIDI transposition); FORMANT becomes an offset from it. "
            "The LFO keeps its own pitch and formant depths."),
      bypass (p.getValueTreeState(), id::bypass, "BYPASS",
              "Bypass with a 20 ms crossfade. The output stays delayed by the reported latency, so the host's "
              "delay compensation remains valid."),
      autoLevel (p.getValueTreeState(), id::autoLevel, "AUTO LEVEL",
                 "Keeps the loudness of the transposed signal at that of the input (K-weighted, as in BS.1770, over half a "
                 "second, up to 12 dB). A transposition with the formants held is quieter upwards. The button shows the gain "
                 "in use; pauses hold it. Presets never change this setting."),
      quality (p.getValueTreeState(), id::quality, "Quality",
               "Look-ahead of the phase vocoder, CPU and latency (48 kHz): Low Latency 10.6 ms, Eco and Balanced 42.6 ms, "
               "High and Ultra 85.3 ms, Offline Master 170.6 ms; engines with PSOLA need at least 82.2 ms. More look-ahead "
               "separates close partials better (chords, strings); a single voice gains little from it. Ultra doubles the "
               "overlap. The latency is reported to the host. Presets never change this setting.", false),
      engine (p.getValueTreeState(), id::algorithm, "Engine",
              "Auto: the mode's preferred engine, the phase vocoder in every mode but Creative. Phase Vocoder: any "
              "material, polyphonic included; with the formants held it rebuilds the harmonics of a voice from its "
              "envelope. PSOLA: monophonic voice, consonants pass untouched. Granular: 12.5 ms and little CPU, formants "
              "follow the pitch, rougher on large shifts. Hybrid: PSOLA on confident monophonic voice, phase vocoder "
              "elsewhere, blended continuously (Auto's choice for Vocal and Monophonic until 0.3.0).", false),
      transient (p.getValueTreeState(), id::transient, "Transients", c::transient,
                 "Sensitivity of the attack detection. Frames never mix the sound before and after an attack; in modes that "
                 "keep a share of the untransposed attack (Transient Preserve) this also sets how much of its first "
                 "milliseconds is kept."),
      consonants (p.getValueTreeState(), id::consonants, "Consonants", c::identity,
                  "Unvoiced consonants (s, sh, f, t) keep their original spectral envelope instead of being "
                  "formant-processed."),
      breath (p.getValueTreeState(), id::breath, "Breath", c::identity,
              "Breaths (quiet unvoiced passages) keep their original spectral envelope."),
      brightness (p.getValueTreeState(), id::brightness, "Brightness", c::identity,
                  "Compensates the change of spectral centroid that a shift causes, with a gentle tilt around 1 kHz."),
      smoothness (p.getValueTreeState(), id::smoothness, "Smoothing", c::formant,
                  "Temporal smoothing of the spectral envelope (up to 40 ms). Reduces formant flutter; too much "
                  "smears fast vowel changes. Bypassed on detected attacks."),
      intensity (p.getValueTreeState(), id::intensity, "Intensity", c::formant,
                 "Formant contrast: 100 % as estimated, 0 % flattens the resonances, 200 % exaggerates them."),
      tilt (p.getValueTreeState(), id::tilt, "Tilt", c::formant,
            "Spectral tilt applied with the formant processing, in dB per octave around 1 kHz."),
      voicePrint (p.getValueTreeState(), id::voicePrint, "Voice Print", c::identity,
                  "How much the plug-in's knowledge of voices shapes what lies between the harmonics of the note being sung. An octave "
                  "down every second new harmonic falls there, and on high notes the notes themselves say little about it. Works "
                  "with the general voice; ten seconds of your own (RECORD MY VOICE) make it yours. Phase vocoder, formants held. "
                  "0 %: off. Presets never change this setting."),
      breathPulse (p.getValueTreeState(), id::breathPulse, "Breath Pulse", c::identity,
                   "The breath of a voice swells with every period. A transposed breath is a steady hiss that the ear takes for a "
                   "second sound: this lets it swell with the new periods, as much as the voice's own breath does. Heard from about "
                   "-7 semitones upwards; larger shifts down keep the swell by themselves. 0 %: off. Presets never change this setting."),
      assistantPanel (p.getAssistant()),
      fixedNote (p.getValueTreeState(), id::fixedNote, "FIXED NOTE",
                 "Holds one voice on a single note, whatever it sings: the robot effect. Consonants and breaths keep their "
                 "sound, the vowels stay where they are (PRESERVE). With MIDI set to notes the key you hold is the note; with "
                 "no key down it is NOTE. PITCH, FINE and the LFO move the note. Chords are not held."),
      glide (p.getValueTreeState(), id::glide, "GLIDE",
             "Slides from one note to the next instead of jumping: for MIDI notes and for FIXED NOTE."),
      glideLegato (p.getValueTreeState(), id::glideLegato, "LEGATO ONLY",
                   "Slides only when a key is pressed while another one is still down; a detached note starts at its pitch."),
      note (p.getValueTreeState(), id::note, "Note", c::pitch,
            "The note FIXED NOTE holds while no MIDI key is down (C4 = middle C, A4 = 440 Hz)."),
      fixedAmount (p.getValueTreeState(), id::fixedAmount, "Amount", c::pitch,
                   "How much of the sung melody FIXED NOTE takes out: 100 % holds the note exactly, less lets part of the melody "
                   "and of the vibrato through."),
      glideTime (p.getValueTreeState(), id::glideTime, "Glide Time", c::modulation,
                 "Time from one note to the next, the same for every interval."),
      lfoRate (p.getValueTreeState(), id::lfoRate, "LFO Rate", c::modulation,
               "Rate of the sine LFO (Hz). Ignored while SYNC is on."),
      lfoPitch (p.getValueTreeState(), id::lfoPitch, "Pitch Depth", c::modulation,
                "Peak pitch modulation (vibrato) in semitones."),
      lfoFormant (p.getValueTreeState(), id::lfoFormant, "Formant Depth", c::modulation,
                  "Peak formant modulation in semitones."),
      bendRange (p.getValueTreeState(), id::bendRange, "Bend Range", c::modulation,
                 "Transposition at full pitch-wheel deflection."),
      lfoSync (p.getValueTreeState(), id::lfoSync, "SYNC",
               "Locks the LFO to the host tempo; while the transport plays its phase follows the song position."),
      lfoDivision (p.getValueTreeState(), id::lfoDivision, "Division", "LFO period in note values when SYNC is on.", false),
      midiMode (p.getValueTreeState(), id::midiMode, "MIDI",
                "Pitch Bend: the wheel transposes by +- Bend Range. Notes: a held note transposes relative to middle C "
                "(MIDI note 60, C4), last note wins, release returns to 0. Bend + Notes: both. With FIXED NOTE on (NOTE page) "
                "the held note is the one the voice is kept on.", false),
      stereo (p.getValueTreeState(), id::stereo, "Stereo",
              "Linked: one analysis and identical processing for both channels, so the stereo image is kept. "
              "Independent: each channel analysed and processed on its own. Mid/Side: mid and side processed "
              "independently.", false),
      integrity (p.getValueTreeState(), id::integrity, "Integrity (ZAIC)",
                 "ZYGOTE Adaptive Integrity Control. Manual: nothing changes on its own. Assisted: an engine is "
                 "recommended and nothing is applied. Adaptive: the engine blend, transient handling, envelope "
                 "smoothing and correction limit follow the measured artefact risk.", false)
{
    for (int i = 0; i < 4; ++i)
    {
        formantShift[(std::size_t) i] = std::make_unique<ui::Knob> (p.getValueTreeState(), id::formantShift[(std::size_t) i],
                                                                    kShiftNames[i], c::formant, formantShiftTip (i));
        formantGain[(std::size_t) i] = std::make_unique<ui::Knob> (p.getValueTreeState(), id::formantGain[(std::size_t) i],
                                                                   kGainNames[i], c::formant.brighter (0.25f), formantGainTip (i));
    }

    latencyLabel.setJustificationType (juce::Justification::centredRight);
    latencyLabel.setColour (juce::Label::textColourId, c::textSecondary);
    latencyLabel.setTooltip ("Latency reported to the host for the current quality, mode and engine.");
    for (auto* l : { &identityHint, &formantReadout, &voiceName, &tasteHint, &voiceHint, &noteHint, &modulationHint, &engineStatus })
        setupHint (*l);
    formantReadout.setJustificationType (juce::Justification::topLeft);
    engineStatus.setJustificationType (juce::Justification::topLeft);

    qualitySuggestion.setTooltip ("Chords detected: the frames of Eco and Low Latency are too short to separate their partials, which "
                                  "adds roughness. High Quality looks further ahead (85.3 ms of latency). Nothing changes until you "
                                  "click.");
    qualitySuggestion.setColour (juce::TextButton::buttonColourId, c::warning.withAlpha (0.35f));
    qualitySuggestion.onClick = [this] {
        if (! haveSnapshot || snapshot.recommendedQuality < 0)
            return;
        if (auto* prm = processor.getValueTreeState().getParameter (id::quality))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) snapshot.recommendedQuality));
            prm->endChangeGesture();
        }
    };
    qualitySuggestion.setVisible (false);

    recordVoice.setTooltip ("Ten seconds of singing: A, E, I, O, U, each sliding up an octave and back. The plug-in learns the shape of your "
                            "mouth from it, on this computer, and keeps no recording.");
    recordVoice.onClick = [this] { processor.getAssistant().recordVoice(); };
    voiceMenu.setTooltip ("Voices you saved, and the general voice.");
    voiceMenu.onClick = [this] { showVoiceMenu(); };
    taste.setTooltip ("Eight short comparisons on your own phrase, then PRESERVE, FORMANT, TILT and INTENSITY go where you liked them best. "
                      "Both versions are equally loud. Nothing changes until you keep the result.");
    taste.onClick = [this] { processor.getAssistant().startTaste(); };
    undoTaste.setTooltip ("Puts the four knobs back to where they were before the last TASTE TEST.");
    undoTaste.onClick = [this] { processor.getAssistant().undo(); updateVoiceReadout(); };
    assistantPanel.onSaveVoice = [this] { saveVoiceAs(); };

    applyRecommended.setTooltip ("In Assisted mode: set the engine to the one ZAIC recommends for the current material.");
    applyRecommended.onClick = [this] {
        if (! haveSnapshot)
            return;
        if (auto* prm = processor.getValueTreeState().getParameter (id::algorithm))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) juce::jlimit (0, zp::kNumAlgorithms - 1, snapshot.recommendedAlgorithm)));
            prm->endChangeGesture();
        }
    };

    for (auto* b : { &aButton, &bButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (0x7a1b);
        b->setColour (juce::TextButton::buttonOnColourId, c::accent.withAlpha (0.55f));
    }
    aButton.setTooltip ("Settings A. Switching stores the current settings in the active slot and recalls the other.");
    bButton.setTooltip ("Settings B. The first switch to B starts from a copy of A.");
    copyButton.setTooltip ("Copy the current settings to the other slot.");
    aButton.onClick = [this] { if (aButton.getToggleState()) { processor.selectAbSlot (0); updateAbButtons(); } };
    bButton.onClick = [this] { if (bButton.getToggleState()) { processor.selectAbSlot (1); updateAbButtons(); } };
    copyButton.onClick = [this] { processor.copyCurrentToOtherSlot(); };
    updateAbButtons();

    for (auto* b : { &pageIdentity, &pageFormants, &pageVoice, &pageNote, &pageModulation, &pageEngine })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (0x5a18);
        b->setColour (juce::TextButton::buttonOnColourId, c::panelRaised.brighter (0.25f));
        b->setColour (juce::TextButton::textColourOnId, c::textPrimary); // the page in use: bright on its grey tab
    }
    pageIdentity.setTooltip ("Transients, consonants, breath, brightness and the envelope processing.");
    pageFormants.setTooltip ("Individual control of the tracked formants F1-F4.");
    pageVoice.setTooltip ("Your voice print, a breath in time with the new pitch, and settings found by ear.");
    pageNote.setTooltip ("Hold the voice on one note (robot effect) and slide between notes.");
    pageModulation.setTooltip ("LFO (free or tempo-synced) and MIDI control of the pitch.");
    pageEngine.setTooltip ("Stereo processing, integrity control and what the engines are doing.");
    pageIdentity.onClick = [this] { if (pageIdentity.getToggleState()) showPage (Page::Identity); };
    pageFormants.onClick = [this] { if (pageFormants.getToggleState()) showPage (Page::Formants); };
    pageVoice.onClick = [this] { if (pageVoice.getToggleState()) showPage (Page::Voice); };
    pageNote.onClick = [this] { if (pageNote.getToggleState()) showPage (Page::Note); };
    pageModulation.onClick = [this] { if (pageModulation.getToggleState()) showPage (Page::Modulation); };
    pageEngine.onClick = [this] { if (pageEngine.getToggleState()) showPage (Page::Engine); };
    pageIdentity.setToggleState (true, juce::dontSendNotification);

    for (juce::Component* comp : std::initializer_list<juce::Component*> {
             &modeSelector, &presetBar, &inputMeter, &outputMeter, &spectrumView, &pitchView, &artifactMonitor, &pitch,
             &fine, &formant, &preserve, &mix, &output, &link, &bypass, &autoLevel, &quality, &engine, &latencyLabel, &transient,
             &consonants, &breath, &brightness, &smoothness, &intensity, &tilt, &identityHint, &formantReadout, &lfoRate,
             &lfoPitch, &lfoFormant, &bendRange, &lfoSync, &lfoDivision, &midiMode, &modulationHint, &stereo, &integrity,
             &applyRecommended, &engineStatus, &aButton, &bButton, &copyButton, &advancedButton, &pageIdentity,
             &qualitySuggestion,
             &pageFormants, &pageVoice, &voicePrint, &breathPulse, &recordVoice, &voiceMenu, &taste, &undoTaste, &voiceName, &tasteHint, &voiceHint,
             &pageNote, &fixedNote, &note, &fixedAmount, &glide, &glideTime, &glideLegato, &noteHint,
             &pageModulation, &pageEngine })
        addAndMakeVisible (comp);
    for (int i = 0; i < 4; ++i)
    {
        addAndMakeVisible (*formantShift[(std::size_t) i]);
        addAndMakeVisible (*formantGain[(std::size_t) i]);
    }

    addChildComponent (assistantPanel);

    // After the children exist, so that every child is rebuilt with it.
    setLookAndFeel (&lookAndFeel);

    advancedButton.setClickingTogglesState (true);
    advancedButton.setToggleState (true, juce::dontSendNotification);
    advancedButton.setTooltip ("Show or hide the advanced controls.");
    advancedButton.onClick = [this] { setAdvancedVisible (advancedButton.getToggleState()); };

    updatePageVisibility();
    updateReadouts();
    setResizable (true, true);
    setResizeLimits (960, 640, 1920, 1280);
    setSize (1120, 740);
    startTimerHz (50);
}

ZygotePitchEditor::~ZygotePitchEditor()
{
    stopTimer();
    processor.getAssistant().cancel(); // nobody is left to answer: the plug-in goes back to its work
    setLookAndFeel (nullptr);
}

void ZygotePitchEditor::updateAbButtons()
{
    const int slot = processor.getAbSlot();
    aButton.setToggleState (slot == 0, juce::dontSendNotification);
    bButton.setToggleState (slot == 1, juce::dontSendNotification);
    copyButton.setButtonText (slot == 0 ? "A > B" : "B > A");
}

void ZygotePitchEditor::showPage (Page newPage)
{
    page = newPage;
    pageIdentity.setToggleState (page == Page::Identity, juce::dontSendNotification);
    pageFormants.setToggleState (page == Page::Formants, juce::dontSendNotification);
    pageVoice.setToggleState (page == Page::Voice, juce::dontSendNotification);
    pageNote.setToggleState (page == Page::Note, juce::dontSendNotification);
    pageModulation.setToggleState (page == Page::Modulation, juce::dontSendNotification);
    pageEngine.setToggleState (page == Page::Engine, juce::dontSendNotification);
    updatePageVisibility();
    resized();
}

void ZygotePitchEditor::setAdvancedVisible (bool visible)
{
    advancedVisible = visible;
    updatePageVisibility();
    resized();
}

void ZygotePitchEditor::updatePageVisibility()
{
    const bool idn = advancedVisible && page == Page::Identity;
    const bool frm = advancedVisible && page == Page::Formants;
    const bool voc = advancedVisible && page == Page::Voice;
    const bool nte = advancedVisible && page == Page::Note;
    const bool mod = advancedVisible && page == Page::Modulation;
    const bool eng = advancedVisible && page == Page::Engine;
    for (juce::Component* comp : std::initializer_list<juce::Component*> {
             &transient, &consonants, &breath, &brightness, &smoothness, &intensity, &tilt, &identityHint })
        comp->setVisible (idn);
    for (int i = 0; i < 4; ++i)
    {
        formantShift[(std::size_t) i]->setVisible (frm);
        formantGain[(std::size_t) i]->setVisible (frm);
    }
    formantReadout.setVisible (frm);
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &voicePrint, &breathPulse, &recordVoice, &voiceMenu, &taste, &voiceName, &tasteHint, &voiceHint })
        comp->setVisible (voc);
    undoTaste.setVisible (voc && processor.getAssistant().mayUndo());
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &fixedNote, &note, &fixedAmount, &glide, &glideTime, &glideLegato, &noteHint })
        comp->setVisible (nte);
    for (juce::Component* comp : std::initializer_list<juce::Component*> {
             &lfoRate, &lfoPitch, &lfoFormant, &bendRange, &lfoSync, &lfoDivision, &midiMode, &modulationHint })
        comp->setVisible (mod);
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &stereo, &integrity, &applyRecommended, &engineStatus })
        comp->setVisible (eng);
    for (auto* b : { &pageIdentity, &pageFormants, &pageVoice, &pageNote, &pageModulation, &pageEngine })
        b->setVisible (advancedVisible);
}

void ZygotePitchEditor::paint (juce::Graphics& g)
{
    g.fillAll (c::background);
    juce::ColourGradient vignette (juce::Colour (0xff1b1e23), (float) getWidth() * 0.5f, 0.0f, c::background,
                                   (float) getWidth() * 0.5f, (float) getHeight(), false);
    g.setGradientFill (vignette);
    g.fillRect (getLocalBounds());

    auto h = headerArea.toFloat();
    g.setColour (c::textPrimary);
    g.setFont (ui::displayFont (h.getHeight() * 0.46f));
    g.drawText ("ZYGOTE PITCH", h.withTrimmedLeft (18.0f), juce::Justification::centredLeft);
    const float titleW = juce::GlyphArrangement::getStringWidth (ui::displayFont (h.getHeight() * 0.46f), "ZYGOTE PITCH");
    g.setColour (c::textMuted);
    g.setFont (ui::font (h.getHeight() * 0.22f, true));
    g.drawText (juce::String (juce::CharPointer_UTF8 ("PITCH & FORMANT PROCESSING  \xc2\xb7  ZIPTA")),
                h.withTrimmedLeft (30.0f + titleW), juce::Justification::centredLeft);
    g.setColour (c::panelEdge);
    g.drawHorizontalLine (headerArea.getBottom(), 0.0f, (float) getWidth());
}

void ZygotePitchEditor::layoutIdentityPage (juce::Rectangle<int> adv)
{
    const int w = adv.getWidth() / 12;
    for (juce::Component* cell : std::initializer_list<juce::Component*> {
             &transient, &consonants, &breath, &brightness, &smoothness, &intensity, &tilt })
        cell->setBounds (adv.removeFromLeft (w));
    identityHint.setBounds (adv.reduced (12, 8));
}

void ZygotePitchEditor::layoutFormantsPage (juce::Rectangle<int> adv)
{
    const int w = adv.getWidth() / 12;
    for (int i = 0; i < 4; ++i)
    {
        formantShift[(std::size_t) i]->setBounds (adv.removeFromLeft (w));
        formantGain[(std::size_t) i]->setBounds (adv.removeFromLeft (w));
    }
    formantReadout.setBounds (adv.reduced (12, 8));
}

void ZygotePitchEditor::layoutVoicePage (juce::Rectangle<int> adv)
{
    const int w = adv.getWidth() / 12, h = juce::jlimit (24, 32, adv.getHeight() / 4);
    voicePrint.setBounds (adv.removeFromLeft (w));
    {
        auto cell = adv.removeFromLeft (w * 3).reduced (8, 0);
        auto row = cell.removeFromBottom (cell.getHeight() / 2).withSizeKeepingCentre (cell.getWidth(), h);
        voiceMenu.setBounds (row.removeFromRight (row.getWidth() / 3));
        row.removeFromRight (6);
        recordVoice.setBounds (row);
        voiceName.setBounds (cell.withTrimmedTop (4));
    }
    adv.removeFromLeft (w / 4);
    breathPulse.setBounds (adv.removeFromLeft (w));
    adv.removeFromLeft (w / 4);
    {
        auto cell = adv.removeFromLeft (w * 5 / 2).reduced (8, 0);
        auto row = cell.removeFromBottom (cell.getHeight() / 2).withSizeKeepingCentre (cell.getWidth(), h);
        undoTaste.setBounds (row.removeFromRight (row.getWidth() / 3));
        if (undoTaste.isVisible())
            row.removeFromRight (6);
        else
            row = row.withRight (undoTaste.getRight());
        taste.setBounds (row);
        tasteHint.setBounds (cell.withTrimmedTop (4));
    }
    voiceHint.setBounds (adv.reduced (12, 8));
}

void ZygotePitchEditor::layoutNotePage (juce::Rectangle<int> adv)
{
    const int w = adv.getWidth() / 12;
    auto toggle = [&adv, w] (ui::Toggle& t) {
        auto cell = adv.removeFromLeft (w + w / 3).reduced (6, 0);
        t.setBounds (cell.withSizeKeepingCentre (cell.getWidth(), juce::jmin (30, cell.getHeight() / 3)));
    };
    toggle (fixedNote);
    note.setBounds (adv.removeFromLeft (w));
    fixedAmount.setBounds (adv.removeFromLeft (w));
    adv.removeFromLeft (w / 3);
    toggle (glide);
    glideTime.setBounds (adv.removeFromLeft (w));
    toggle (glideLegato);
    noteHint.setBounds (adv.reduced (12, 8));
}

void ZygotePitchEditor::layoutModulationPage (juce::Rectangle<int> adv)
{
    const int w = adv.getWidth() / 12;
    lfoRate.setBounds (adv.removeFromLeft (w));
    {
        auto cell = adv.removeFromLeft (w).reduced (6, 0);
        lfoSync.setBounds (cell.withSizeKeepingCentre (cell.getWidth(), juce::jmin (30, cell.getHeight() / 3)));
    }
    lfoDivision.setBounds (adv.removeFromLeft (w + w / 2).reduced (4, juce::jmax (0, adv.getHeight() / 2 - 26)));
    lfoPitch.setBounds (adv.removeFromLeft (w));
    lfoFormant.setBounds (adv.removeFromLeft (w));
    adv.removeFromLeft (w / 2);
    midiMode.setBounds (adv.removeFromLeft (w + w / 2).reduced (4, juce::jmax (0, adv.getHeight() / 2 - 26)));
    bendRange.setBounds (adv.removeFromLeft (w));
    modulationHint.setBounds (adv.reduced (12, 8));
}

void ZygotePitchEditor::layoutEnginePage (juce::Rectangle<int> adv)
{
    const int w = adv.getWidth() / 12;
    const int padY = juce::jmax (0, adv.getHeight() / 2 - 26);
    stereo.setBounds (adv.removeFromLeft (w * 2).reduced (6, padY));
    integrity.setBounds (adv.removeFromLeft (w * 2).reduced (6, padY));
    {
        auto cell = adv.removeFromLeft (w * 2 + w / 2).reduced (10, 0);
        applyRecommended.setBounds (cell.withSizeKeepingCentre (cell.getWidth(), juce::jmin (30, cell.getHeight() / 3)));
    }
    engineStatus.setBounds (adv.reduced (12, 8));
}

void ZygotePitchEditor::resized()
{
    auto r = getLocalBounds();
    const float sy = (float) getHeight() / 740.0f;
    auto px = [sy] (float v) { return juce::roundToInt (v * sy); };

    headerArea = r.removeFromTop (px (56.0f));
    {
        auto h = headerArea.reduced (px (14.0f), px (12.0f));
        bypass.setBounds (h.removeFromRight (px (104.0f)));
        h.removeFromRight (px (12.0f));
        copyButton.setBounds (h.removeFromRight (px (58.0f)));
        h.removeFromRight (px (4.0f));
        bButton.setBounds (h.removeFromRight (px (34.0f)));
        h.removeFromRight (px (4.0f));
        aButton.setBounds (h.removeFromRight (px (34.0f)));
        h.removeFromRight (px (16.0f));
        presetBar.setBounds (h.removeFromRight (juce::jmin (px (440.0f), h.getWidth() - px (330.0f))).reduced (0, px (1.0f)));
    }

    r.reduce (px (14.0f), px (10.0f));
    {
        auto row = r.removeFromTop (px (38.0f));
        engine.setBounds (row.removeFromRight (px (150.0f)));
        row.removeFromRight (px (8.0f));
        quality.setBounds (row.removeFromRight (px (150.0f)));
        row.removeFromRight (px (14.0f));
        modeSelector.setBounds (row.reduced (0, px (2.0f)));
    }
    r.removeFromTop (px (10.0f));

    {
        auto bar = r.removeFromBottom (px (26.0f));
        const int tabW = px (88.0f);
        pageIdentity.setBounds (bar.removeFromLeft (tabW));
        bar.removeFromLeft (px (4.0f));
        pageFormants.setBounds (bar.removeFromLeft (tabW));
        bar.removeFromLeft (px (4.0f));
        pageVoice.setBounds (bar.removeFromLeft (tabW));
        bar.removeFromLeft (px (4.0f));
        pageNote.setBounds (bar.removeFromLeft (tabW));
        bar.removeFromLeft (px (4.0f));
        pageModulation.setBounds (bar.removeFromLeft (tabW));
        bar.removeFromLeft (px (4.0f));
        pageEngine.setBounds (bar.removeFromLeft (tabW));
        latencyLabel.setBounds (bar.removeFromRight (px (230.0f)));
        bar.removeFromRight (px (8.0f));
        qualitySuggestion.setBounds (bar.removeFromRight (px (150.0f)));
        advancedButton.setBounds (bar.withSizeKeepingCentre (px (130.0f), bar.getHeight()));
    }
    if (advancedVisible)
    {
        r.removeFromBottom (px (4.0f));
        auto adv = r.removeFromBottom (px (112.0f));
        r.removeFromBottom (px (6.0f));
        switch (page)
        {
            case Page::Identity:   layoutIdentityPage (adv); break;
            case Page::Formants:   layoutFormantsPage (adv); break;
            case Page::Voice:      layoutVoicePage (adv); break;
            case Page::Note:       layoutNotePage (adv); break;
            case Page::Modulation: layoutModulationPage (adv); break;
            case Page::Engine:     layoutEnginePage (adv); break;
        }
    }
    r.removeFromBottom (px (6.0f));

    auto left = r.removeFromLeft (px (70.0f));
    inputMeter.setBounds (left.reduced (0, px (2.0f)));
    r.removeFromLeft (px (10.0f));

    auto right = r.removeFromRight (px (110.0f));
    output.setBounds (right.removeFromBottom (px (100.0f)));
    autoLevel.setBounds (right.removeFromBottom (px (28.0f)).reduced (px (2.0f), px (2.0f)));
    outputMeter.setBounds (right.reduced (0, px (2.0f)));
    r.removeFromRight (px (10.0f));

    auto knobs = r.removeFromBottom (px (124.0f));
    r.removeFromBottom (px (8.0f));
    assistantPanel.setBounds (r);
    auto lower = r.removeFromBottom (juce::roundToInt ((float) r.getHeight() * 0.47f));
    r.removeFromBottom (px (8.0f));
    spectrumView.setBounds (r);
    artifactMonitor.setBounds (lower.removeFromRight (juce::roundToInt ((float) lower.getWidth() * 0.46f)));
    lower.removeFromRight (px (8.0f));
    pitchView.setBounds (lower);

    const int bigW = juce::jmin (knobs.getWidth() / 5, px (150.0f));
    const int linkW = px (90.0f);
    const int smallW = (knobs.getWidth() - 2 * bigW - linkW) / 3;
    pitch.setBounds (knobs.removeFromLeft (bigW));
    fine.setBounds (knobs.removeFromLeft (smallW).reduced (0, px (10.0f)));
    formant.setBounds (knobs.removeFromLeft (bigW));
    preserve.setBounds (knobs.removeFromLeft (smallW).reduced (0, px (10.0f)));
    {
        auto cell = knobs.removeFromLeft (linkW).reduced (px (6.0f), 0);
        link.setBounds (cell.withSizeKeepingCentre (cell.getWidth(), px (30.0f)));
    }
    mix.setBounds (knobs.reduced (0, px (10.0f)));
}

void ZygotePitchEditor::saveVoiceAs()
{
    ui::askForText (*this, "Save voice", "Name of the singer:", processor.getVoice().name, [this] (const juce::String& name) {
        auto voice = processor.getVoice();
        voice.name = name;
        if (const auto r = assist::saveVoice (voice); r.failed())
            ui::showProblem (*this, "Voice", r.getErrorMessage());
        else
            processor.setVoice (voice);
        updateVoiceReadout();
    });
}

void ZygotePitchEditor::showVoiceMenu()
{
    const auto files = std::make_shared<std::vector<juce::File>> (assist::savedVoices());
    const auto voice = processor.getVoice();
    juce::PopupMenu menu;
    menu.addItem (1, "General voice (no recording)", true, ! voice.print.learned);
    if (! files->empty())
        menu.addSectionHeader ("Saved voices");
    for (std::size_t i = 0; i < files->size(); ++i)
        menu.addItem (100 + (int) i, (*files)[i].getFileNameWithoutExtension(), true, voice.print.learned && (*files)[i].getFileNameWithoutExtension() == juce::File::createLegalFileName (voice.name));
    menu.addSeparator();
    menu.addItem (2, "Save this voice...", voice.print.learned);
    menu.addItem (3, "Show folder");
    juce::Component::SafePointer<ZygotePitchEditor> alive (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&voiceMenu), [alive, files] (int result) {
        if (alive == nullptr || result <= 0)
            return;
        auto& p = alive->processor;
        if (result == 1)
            p.setVoice ({});
        else if (result == 2)
            alive->saveVoiceAs();
        else if (result == 3)
        {
            const auto dir = assist::voiceDirectory();
            dir.createDirectory();
            dir.revealToUser();
        }
        else if (result - 100 < (int) files->size())
        {
            assist::VoiceProfile v;
            if (const auto r = assist::VoiceProfile::fromJson ((*files)[(std::size_t) (result - 100)].loadFileAsString(), v); r.failed())
                ui::showProblem (*alive, "Voice", r.getErrorMessage());
            else
            {
                p.setVoice (v);
                if (p.getValueTreeState().getRawParameterValue (id::voicePrint)->load() <= 0.0f)
                    params::setNatural (p.getValueTreeState(), id::voicePrint, 1.0f);
            }
        }
        alive->updateVoiceReadout();
    });
}

void ZygotePitchEditor::updateVoiceReadout()
{
    auto& vts = processor.getValueTreeState();
    const auto voice = processor.getVoice();
    const bool on = vts.getRawParameterValue (id::voicePrint)->load() > 0.0f;
    if (voice.print.learned)
        voiceName.setText ((voice.name.isNotEmpty() ? voice.name : juce::String ("Your voice")) + ", learned from " + ui::noteName (voice.print.lowHz).upToFirstOccurrenceOf (" ", false, false)
                               + " to " + ui::noteName (voice.print.highHz).upToFirstOccurrenceOf (" ", false, false) + (on ? "." : ". Turn VOICE PRINT up to use it."),
                           juce::dontSendNotification);
    else
        voiceName.setText (on ? "General voice. Ten seconds of yours come closer." : "Ten seconds of singing teach the plug-in your voice.", juce::dontSendNotification);
    const bool undoable = processor.getAssistant().mayUndo();
    tasteHint.setText (undoable ? "Your taste is set." : "Eight A/B questions on your own phrase set the formant knobs.", juce::dontSendNotification);
    if (undoTaste.isVisible() != (undoable && voiceMenu.isVisible()))
    {
        updatePageVisibility();
        resized();
    }
    juce::String h;
    if (haveSnapshot && on && snapshot.voiceTrust > 0.0f)
        h << (snapshot.voiceTrust > 0.5f ? "This sounds like a voice: the print is at work. " : "This does not sound like a voice: the print holds back. ");
    if (haveSnapshot && snapshot.breathSwell > 0.0f)
        h << "The breath swells by " << juce::roundToInt (100.0f * snapshot.breathSwell) << " % with every period.";
    if (h.isEmpty())
        h = "Both knobs belong to the voice, not to the sound: presets leave them alone.";
    voiceHint.setText (h, juce::dontSendNotification);
}

void ZygotePitchEditor::updateReadouts()
{
    updateVoiceReadout();
    auto& vts = processor.getValueTreeState();
    const double fs = processor.getCurrentSampleRate();
    const int latency = processor.computeLatency();
    latencyLabel.setText ("LATENCY " + juce::String (1000.0 * latency / fs, 1) + " ms (" + juce::String (latency) + " smp)",
                          juce::dontSendNotification);

    if (! haveSnapshot)
    {
        identityHint.setText ("Analysis appears here while audio plays.", juce::dontSendNotification);
        formantReadout.setText ("Tracked formants appear here while audio plays.", juce::dontSendNotification);
        engineStatus.setText ("Engine status appears here while audio plays.", juce::dontSendNotification);
    }
    else
    {
        const auto& s = snapshot;
        identityHint.setText ("Now: unvoiced " + juce::String (juce::roundToInt (s.unvoiced * 100.0f)) + " %, polyphony "
                                  + juce::String (juce::roundToInt (s.polyphony * 100.0f)) + " %, onsets "
                                  + juce::String (s.transientRate, 1) + "/s. Consonant and breath protection act on unvoiced "
                                  "frames; transient preservation on detected onsets.",
                              juce::dontSendNotification);
        juce::String fr;
        for (int i = 0; i < 4; ++i)
        {
            // As in the display: a formant is shown while its confidence is above 5 %.
            const float fi = s.inputFormantConf[(std::size_t) i] > 0.05f ? s.inputFormantHz[(std::size_t) i] : 0.0f;
            const float fo = s.outputFormantConf[(std::size_t) i] > 0.05f ? s.outputFormantHz[(std::size_t) i] : 0.0f;
            fr << "F" << (i + 1) << "  in " << (fi > 0.0f ? juce::String (juce::roundToInt (fi)) + " Hz" : juce::String ("--"))
               << " (" << juce::roundToInt (s.inputFormantConf[(std::size_t) i] * 100.0f) << " %)   out "
               << (fo > 0.0f ? juce::String (juce::roundToInt (fo)) + " Hz" : juce::String ("--")) << "\n";
        }
        formantReadout.setText (fr.trimEnd(), juce::dontSendNotification);

        const float total = juce::jmax (1.0e-6f, s.weightPv + s.weightPsola + s.weightGranular);
        juce::String es;
        es << "Blend: phase vocoder " << juce::roundToInt (100.0f * s.weightPv / total) << " %, PSOLA "
           << juce::roundToInt (100.0f * s.weightPsola / total) << " %, granular "
           << juce::roundToInt (100.0f * s.weightGranular / total) << " %.\n"
           << "Strategies: " << ui::strategyText (s.strategies) << ".\n"
           << "Recommended: " << zp::algorithmName ((zp::Algorithm) juce::jlimit (0, zp::kNumAlgorithms - 1, s.recommendedAlgorithm))
           << ".  Stereo correlation in " << juce::String (s.stereoCorrelationIn, 2) << " / out " << juce::String (s.stereoCorrelationOut, 2) << ".";
        engineStatus.setText (es, juce::dontSendNotification);
    }
    const auto integrityMode = (zp::IntegrityMode) juce::roundToInt (vts.getRawParameterValue (id::integrity)->load());
    applyRecommended.setEnabled (integrityMode == zp::IntegrityMode::Assisted && haveSnapshot);
    qualitySuggestion.setVisible (haveSnapshot && snapshot.recommendedQuality >= 0);
    const bool levelOn = vts.getRawParameterValue (id::autoLevel)->load() >= 0.5f;
    const float levelDb = std::abs (snapshot.autoLevelDb) < 0.05f ? 0.0f : snapshot.autoLevelDb;
    autoLevel.button.setButtonText (levelOn && haveSnapshot ? "AUTO " + juce::String (levelDb > 0.0f ? "+" : "") + juce::String (levelDb, 1) + " dB"
                                                            : juce::String ("AUTO LEVEL"));

    const auto mm = (MidiMode) juce::roundToInt (vts.getRawParameterValue (id::midiMode)->load());
    const bool synced = vts.getRawParameterValue (id::lfoSync)->load() >= 0.5f;
    juce::String mh;
    mh << "MIDI: " << midiModeName (mm);
    if (mm != MidiMode::Off)
    {
        const float off = processor.getMeters().midiOffset.load (std::memory_order_relaxed);
        mh << ", transposing " << (off >= 0.0f ? "+" : "") << juce::String (off, 2) << " st";
    }
    mh << ".  LFO: " << (synced ? "synced to the host tempo." : "free running.");
    modulationHint.setText (mh, juce::dontSendNotification);

    const bool held = vts.getRawParameterValue (id::fixedNote)->load() >= 0.5f, slides = vts.getRawParameterValue (id::glide)->load() >= 0.5f;
    const int key = processor.getMeters().midiNote.load (std::memory_order_relaxed);
    const int n = key >= 0 ? key : juce::roundToInt (vts.getRawParameterValue (id::note)->load());
    juce::String nh;
    if (held)
        nh << "Held on " << noteName (n) << " (" << juce::String (440.0 * std::exp2 ((n - 69) / 12.0), 1) << " Hz), "
           << (key >= 0 ? "from the MIDI key." : (mm == MidiMode::Notes || mm == MidiMode::BendAndNotes ? "until a MIDI key is down." : "MIDI set to notes can play it."));
    else
        nh << "The voice keeps its melody.";
    if (slides)
        nh << (held || mm == MidiMode::Notes || mm == MidiMode::BendAndNotes ? "  Notes slide into each other." : "  GLIDE needs notes: FIXED NOTE, or MIDI set to notes (MODULATION).");
    noteHint.setText (nh, juce::dontSendNotification);
    for (auto* comp : { &note, &fixedAmount })
        comp->setAlpha (held ? 1.0f : 0.55f);
    glideTime.setAlpha (slides ? 1.0f : 0.55f);
    glideLegato.setAlpha (slides ? 1.0f : 0.55f);
}

void ZygotePitchEditor::refreshFromProcessor()
{
    auto& assistant = processor.getAssistant();
    assistant.update();
    if (const bool now = assistant.stage() != assist::VoiceAssistant::Stage::Idle; now != guided)
    {
        guided = now;
        assistantPanel.setVisible (now);
        for (juce::Component* comp : std::initializer_list<juce::Component*> { &spectrumView, &pitchView, &artifactMonitor })
            comp->setVisible (! now);
        updateVoiceReadout();
    }
    if (guided)
        assistantPanel.refresh();

    auto& m = const_cast<MeterState&> (processor.getMeters());
    constexpr float dt = 1.0f / 50.0f;
    const int ch = m.numChannels.load (std::memory_order_relaxed);
    inputMeter.push (MeterState::take (m.inputPeak[0]), MeterState::take (m.inputPeak[1]), ch, dt);
    outputMeter.push (MeterState::take (m.outputPeak[0]), MeterState::take (m.outputPeak[1]), ch, dt);

    if (processor.readMonitor (snapshot))
    {
        haveSnapshot = true;
        const auto integrityMode = (zp::IntegrityMode) juce::roundToInt (
            processor.getValueTreeState().getRawParameterValue (id::integrity)->load());
        spectrumView.setSnapshot (snapshot);
        pitchView.push (snapshot);
        artifactMonitor.setSnapshot (snapshot, integrityMode);
    }

    if (++refreshCounter % 10 == 0)
    {
        presetBar.update();
        updateAbButtons();
        updateReadouts();
    }
}

} // namespace zygote
