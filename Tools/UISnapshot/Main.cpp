// zpitch_ui_snapshot - renders the plugin editor off-screen to a PNG after processing a synthetic
// sung vowel, so the interface can be reviewed without a host.
//
//   zpitch_ui_snapshot <out.png> [width height [identity|formants|voice|note|modulation|engine|record|taste|result]]
//
// record, taste and result go through the assistant for real: a synthetic singer sings the vowels, or a phrase is played and
// the questions are answered.

#include "PluginEditor/PluginEditor.h"
#include "PluginProcessor/PluginProcessor.h"

#include <cmath>

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf ("usage: zpitch_ui_snapshot <out.png> [width height [identity|formants|voice|note|modulation|engine|record|taste|result]]\n");
        return 2;
    }
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    const int width = argc >= 4 ? std::atoi (argv[2]) : 1120;
    const int height = argc >= 4 ? std::atoi (argv[3]) : 740;
    const juce::String pageName = argc >= 5 ? juce::String (argv[4]) : juce::String ("identity");

    juce::ScopedJuceInitialiser_GUI juceInit;
    zygote::ZygotePitchProcessor processor;
    auto set = [&processor] (const char* pid, float v) {
        if (auto* p = processor.getValueTreeState().getParameter (pid))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    };
    set (zygote::params::id::pitch, 3.0f);
    set (zygote::params::id::preserve, 1.0f);
    if (pageName == "note")
    {
        // The page in use: the voice held on A3, gliding.
        set (zygote::params::id::pitch, 0.0f);
        set (zygote::params::id::fixedNote, 1.0f);
        set (zygote::params::id::note, 57.0f);
        set (zygote::params::id::glide, 1.0f);
    }
    if (pageName == "voice" || pageName == "record" || pageName == "taste" || pageName == "result")
    {
        set (zygote::params::id::pitch, pageName == "voice" ? 5.0f : -7.0f);
        set (zygote::params::id::voicePrint, 1.0f);
        set (zygote::params::id::breathPulse, 1.0f);
    }
    const double fs = 48000.0;
    const int block = 480;
    processor.setPlayConfigDetails (2, 2, fs, block);
    processor.prepareToPlay (fs, block);

    std::unique_ptr<juce::AudioProcessorEditor> editorBase (processor.createEditorAndMakeActive());
    auto* editor = dynamic_cast<zygote::ZygotePitchEditor*> (editorBase.get());
    if (editor == nullptr)
        return 1;
    editor->setSize (width, height);
    if (pageName == "formants")
        editor->showPage (zygote::ZygotePitchEditor::Page::Formants);
    else if (pageName == "voice" || pageName == "record" || pageName == "taste" || pageName == "result")
        editor->showPage (zygote::ZygotePitchEditor::Page::Voice);
    else if (pageName == "note")
        editor->showPage (zygote::ZygotePitchEditor::Page::Note);
    else if (pageName == "modulation")
        editor->showPage (zygote::ZygotePitchEditor::Page::Modulation);
    else if (pageName == "engine")
        editor->showPage (zygote::ZygotePitchEditor::Page::Engine);

    // About 6 s of a sung /a/ (f0 around 196 Hz with a 5 Hz vibrato), formants of an adult voice,
    // short unvoiced bursts between phrases and a little noise.
    struct F { double f, bw; };
    const F formants[] = { { 730, 90 }, { 1090, 110 }, { 2440, 160 }, { 3400, 250 } };
    auto envelope = [&] (double f) {
        double g = 1.0;
        for (const auto& x : formants)
        {
            const double w = 2 * juce::MathConstants<double>::pi * f, w0 = 2 * juce::MathConstants<double>::pi * x.f,
                         b = 2 * juce::MathConstants<double>::pi * x.bw;
            g *= (w0 * w0) / std::sqrt ((w0 * w0 - w * w) * (w0 * w0 - w * w) + (b * w) * (b * w));
        }
        return g * 2.0 / (1.0 + (f / 100.0) * (f / 100.0)) * (f / 100.0);
    };
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    juce::Random rng (7);
    std::vector<double> phases (40, 0.0);
    auto& assistant = processor.getAssistant();
    if (pageName == "record")
        assistant.recordVoice();
    else if (pageName == "taste" || pageName == "result")
        assistant.startTaste();
    const int totalBlocks = pageName == "record" ? 700 : (pageName == "taste" || pageName == "result" ? 700 : 560); // ends inside a voiced phrase
    for (int b = 0; b < totalBlocks; ++b)
    {
        const double t0 = b * block / fs;
        const bool unvoiced = std::fmod (t0, 2.0) > 1.75;
        for (int i = 0; i < block; ++i)
        {
            const double t = t0 + i / fs;
            const double f0 = 196.0 * std::pow (2.0, 0.35 / 12.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.0 * t));
            double v = 0.0;
            if (! unvoiced)
                for (int k = 1; k <= 40 && k * f0 < 9000.0; ++k)
                {
                    phases[(size_t) k - 1] += 2.0 * juce::MathConstants<double>::pi * k * f0 / fs;
                    v += envelope (k * f0) * std::sin (phases[(size_t) k - 1]);
                }
            v *= 0.012;
            if (unvoiced)
                v = 0.05 * (rng.nextFloat() * 2.0f - 1.0f);
            v += 0.0003 * (rng.nextFloat() * 2.0f - 1.0f);
            buffer.setSample (0, i, (float) v);
            buffer.setSample (1, i, (float) v);
        }
        processor.processBlock (buffer, midi);
        if (b % 2 == 0)
            editor->refreshFromProcessor();
    }
    // The assistant works in the background: wait for it, and answer as someone who likes a darker voice.
    using Stage = zygote::assist::VoiceAssistant::Stage;
    const int questions = pageName == "result" ? zygote::pitch::TasteTest::kQuestions : (pageName == "taste" ? 2 : 0);
    const auto until = pageName == "result" ? Stage::Decide : Stage::Ask;
    for (int answered = 0, waited = 0; pageName != "record" && questions > 0 && waited < 3000 && assistant.stage() != Stage::Idle && assistant.stage() != Stage::Failed; ++waited)
    {
        buffer.clear();
        processor.processBlock (buffer, midi);
        editor->refreshFromProcessor();
        if (assistant.stage() == Stage::Ask && answered < questions)
        {
            assistant.answer (answered % 3 == 0 ? zygote::pitch::TasteTest::Answer::A : zygote::pitch::TasteTest::Answer::MuchB);
            ++answered;
        }
        else if (assistant.stage() == until)
            break;
        juce::Thread::sleep (5);
    }
    for (int i = 0; i < 12; ++i)
        editor->refreshFromProcessor();

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat png;
    if (! stream.openedOk() || ! png.writeImageToStream (image, stream))
        return 1;
    std::printf ("wrote %s (%dx%d)\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    editorBase.reset();
    return 0;
}
