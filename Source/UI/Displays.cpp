#include "UI/Displays.h"

#include "DSP/ZIPTA/ZiptaProcessor.h"

namespace zygote::ui
{
namespace
{
    constexpr float kRangeDb = 84.0f;

    juce::Colour severityColour (float v)
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        return v < 0.5f ? colours::identity.interpolatedWith (colours::warning, v * 2.0f)
                        : colours::warning.interpolatedWith (colours::danger, (v - 0.5f) * 2.0f);
    }

    /** Draws the title at the left of the row and returns the rest of the row (for a legend). */
    juce::Rectangle<float> drawTitle (juce::Graphics& g, juce::Rectangle<float>& r, const juce::String& title)
    {
        auto row = r.removeFromTop (18.0f);
        g.setColour (colours::textSecondary);
        g.setFont (font (11.5f, true));
        g.drawText (title, row, juce::Justification::centredLeft);
        return row.withTrimmedLeft (juce::GlyphArrangement::getStringWidth (font (11.5f, true), title) + 12.0f);
    }

    void legendItem (juce::Graphics& g, juce::Rectangle<float>& row, juce::Colour c, const juce::String& text, bool dashed = false)
    {
        const float w = juce::GlyphArrangement::getStringWidth (font (10.5f), text) + 26.0f;
        auto item = row.removeFromRight (w);
        auto swatch = item.removeFromLeft (18.0f).withSizeKeepingCentre (14.0f, 2.0f);
        g.setColour (c);
        if (dashed)
        {
            g.fillRect (swatch.withWidth (5.0f));
            g.fillRect (swatch.withTrimmedLeft (9.0f));
        }
        else
        {
            g.fillRect (swatch);
        }
        g.setColour (colours::textMuted);
        g.setFont (font (10.5f));
        g.drawText (text, item, juce::Justification::centredLeft);
    }

    juce::String formatHz (float hz)
    {
        if (hz <= 0.0f)
            return "--";
        return hz >= 1000.0f ? juce::String (hz / 1000.0f, 2) + " kHz" : juce::String (hz, 1) + " Hz";
    }
} // namespace

juce::String noteName (float hz)
{
    if (hz <= 0.0f)
        return {};
    const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
    const int nearest = juce::roundToInt (midi);
    const int cents = juce::roundToInt ((midi - nearest) * 100.0);
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int octave = nearest / 12 - 1; // scientific pitch notation: A4 = 440 Hz, MIDI note 60 = C4
    juce::String s = juce::String (names[((nearest % 12) + 12) % 12]) + juce::String (octave);
    s << " " << (cents >= 0 ? "+" : "") << cents << " ct";
    return s;
}

juce::String strategyText (int s)
{
    using Z = pitch::ZiptaProcessor;
    juce::StringArray parts;
    if (s & Z::kStratPsolaVoice)       parts.add ("PSOLA for voice");
    if (s & Z::kStratPvFallback)       parts.add ("phase vocoder fallback");
    if (s & Z::kStratTransientBoost)   parts.add ("transient boost");
    if (s & Z::kStratFormantSmoothing) parts.add ("formant smoothing");
    if (s & Z::kStratCorrectionLimit)  parts.add ("correction limit");
    if (s & Z::kStratConsonantGuard)   parts.add ("consonant guard");
    if (s & Z::kStratLowLatency)       parts.add ("low-latency path");
    return parts.isEmpty() ? juce::String ("none") : parts.joinIntoString (", ");
}

//==================================================================================================
SpectrumView::SpectrumView()
{
    setTitle ("Formant monitor");
    setTooltip ("Formant monitor. Input spectrum (grey), output spectrum (blue), and the spectral envelopes: "
                "input (violet), target (white, dashed) and output (green). Markers show the tracked formants "
                "F1-F4 of input (top) and output (bottom); their opacity follows the tracker's confidence. "
                "Envelope error: RMS difference between target and output envelopes, 150 Hz - 6 kHz, "
                "without the gain of AUTO LEVEL.");
    setOpaque (false);
    for (int i = 0; i < pitch::MonitorSnapshot::kPoints; ++i)
        gridHz[(std::size_t) i] = 40.0f * std::pow (16000.0f / 40.0f, (float) i / (pitch::MonitorSnapshot::kPoints - 1));
}

void SpectrumView::setSnapshot (const pitch::MonitorSnapshot& s)
{
    snap = s;
    hasData = true;
    const float fMax = juce::jmax (1000.0f, s.gridMaxHz);
    for (int i = 0; i < pitch::MonitorSnapshot::kPoints; ++i)
        gridHz[(std::size_t) i] = 40.0f * std::pow (fMax / 40.0f, (float) i / (pitch::MonitorSnapshot::kPoints - 1));
    float top = -200.0f;
    for (int i = 0; i < pitch::MonitorSnapshot::kPoints; ++i)
        top = std::max ({ top, s.inputSpectrumDb[(std::size_t) i], s.outputSpectrumDb[(std::size_t) i],
                           s.inputEnvelopeDb[(std::size_t) i] });
    top += 6.0f;
    topDb = (top > topDb || topDb < -150.0f) ? top : topDb + (top - topDb) * 0.04f;
    repaint();
}

float SpectrumView::xFor (float hz, juce::Rectangle<float> r) const
{
    const float fMax = gridHz.back() > 1000.0f ? gridHz.back() : 16000.0f;
    const float t = std::log (juce::jlimit (40.0f, fMax, hz) / 40.0f) / std::log (fMax / 40.0f);
    return r.getX() + t * r.getWidth();
}

float SpectrumView::yFor (float db, juce::Rectangle<float> r) const
{
    return juce::jmap (juce::jlimit (topDb - kRangeDb, topDb, db), topDb - kRangeDb, topDb, r.getBottom(), r.getY());
}

void SpectrumView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r, 6.0f);
    r.reduce (10.0f, 6.0f);
    {
        auto legend = drawTitle (g, r, "FORMANT MONITOR");
        legendItem (g, legend, colours::identity, "Out env");
        legendItem (g, legend, colours::textPrimary.withAlpha (0.8f), "Target", true);
        legendItem (g, legend, colours::formant, "In env");
        legendItem (g, legend, colours::pitch.withAlpha (0.8f), "Out");
        legendItem (g, legend, colours::metalDark.brighter (0.4f), "In");
    }
    auto labels = r.removeFromBottom (14.0f);
    auto plot = r.reduced (2.0f, 2.0f);

    g.setFont (font (10.0f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        if (f > gridHz.back())
            continue;
        const float x = xFor (f, plot);
        g.setColour (colours::panelEdge.withAlpha (0.7f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (colours::textMuted);
        g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f),
                    juce::Rectangle<float> (x - 20.0f, labels.getY(), 40.0f, labels.getHeight()), juce::Justification::centred);
    }
    for (int i = 1; i < 7; ++i)
    {
        const float y = plot.getY() + plot.getHeight() * (float) i / 7.0f;
        g.setColour (colours::panelEdge.withAlpha (0.45f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
    }

    if (! hasData)
    {
        g.setColour (colours::textMuted);
        g.setFont (font (12.0f));
        g.drawText ("Waiting for audio", plot, juce::Justification::centred);
        return;
    }

    constexpr int n = pitch::MonitorSnapshot::kPoints;
    auto curve = [&] (const std::array<float, n>& db) {
        juce::Path p;
        for (int i = 0; i < n; ++i)
        {
            const float x = xFor (gridHz[(std::size_t) i], plot), y = yFor (db[(std::size_t) i], plot);
            if (i == 0)
                p.startNewSubPath (x, y);
            else
                p.lineTo (x, y);
        }
        return p;
    };

    {
        auto fill = curve (snap.inputSpectrumDb);
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setColour (colours::metalDark.withAlpha (0.55f));
        g.fillPath (fill);
    }
    g.setColour (colours::pitch.withAlpha (0.75f));
    g.strokePath (curve (snap.outputSpectrumDb), juce::PathStrokeType (1.0f));
    g.setColour (colours::formant);
    g.strokePath (curve (snap.inputEnvelopeDb), juce::PathStrokeType (1.6f));
    {
        juce::Path dashed;
        const float dashes[] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.3f).createDashedStroke (dashed, curve (snap.targetEnvelopeDb), dashes, 2);
        g.setColour (colours::textPrimary.withAlpha (0.75f));
        g.fillPath (dashed);
    }
    g.setColour (colours::identity);
    g.strokePath (curve (snap.outputEnvelopeDb), juce::PathStrokeType (2.0f));

    // Formant markers: input at the top, output at the bottom.
    g.setFont (font (10.0f, true));
    for (int i = 0; i < 4; ++i)
    {
        const float fi = snap.inputFormantHz[(std::size_t) i], ci = snap.inputFormantConf[(std::size_t) i];
        if (fi > 0.0f && ci > 0.05f)
        {
            const float x = xFor (fi, plot);
            g.setColour (colours::formant.withAlpha (0.25f + 0.65f * ci));
            g.drawLine (x, plot.getY() + 12.0f, x, plot.getY() + plot.getHeight() * 0.45f, 1.2f);
            g.drawText ("F" + juce::String (i + 1), juce::Rectangle<float> (x - 12.0f, plot.getY(), 24.0f, 12.0f), juce::Justification::centred);
        }
        const float fo = snap.outputFormantHz[(std::size_t) i], co = snap.outputFormantConf[(std::size_t) i];
        if (fo > 0.0f && co > 0.05f)
        {
            const float x = xFor (fo, plot);
            g.setColour (colours::identity.withAlpha (0.25f + 0.65f * co));
            g.drawLine (x, plot.getBottom() - plot.getHeight() * 0.3f, x, plot.getBottom() - 12.0f, 1.2f);
            g.drawText ("F" + juce::String (i + 1), juce::Rectangle<float> (x - 12.0f, plot.getBottom() - 12.0f, 24.0f, 12.0f),
                        juce::Justification::centred);
        }
    }

    juce::String readout;
    readout << "Envelope error " << juce::String (snap.envelopeErrorDb, 1) << " dB   Centroid "
            << (snap.centroidShiftOct >= 0.0f ? "+" : "") << juce::String (snap.centroidShiftOct, 2) << " oct";
    g.setColour (colours::textSecondary);
    g.setFont (font (10.5f));
    g.drawText (readout, plot.reduced (6.0f, 2.0f).removeFromTop (14.0f), juce::Justification::centredRight);
}

//==================================================================================================
PitchView::PitchView()
{
    setTitle ("Pitch monitor");
    setTooltip ("Pitch monitor. Input fundamental (violet), target = input x shift (white, dashed) and output "
                "fundamental (blue), measured on the output with the same pitch tracker as the input. Gaps are "
                "unvoiced or uncertain frames. Error: output against target, in cents.");
}

void PitchView::push (const pitch::MonitorSnapshot& s)
{
    last = s;
    hasData = true;
    ring[(std::size_t) writePos] = { s.inputF0, s.targetF0, s.outputF0, s.inputConfidence };
    writePos = (writePos + 1) % kCapacity;
    count = juce::jmin (count + 1, kCapacity);
    const float ref = s.targetF0 > 0.0f ? s.targetF0 : s.inputF0;
    if (ref > 0.0f)
    {
        const float midi = 69.0f + 12.0f * std::log2 (ref / 440.0f);
        centreMidi += (midi - centreMidi) * (std::abs (midi - centreMidi) > 10.0f ? 1.0f : 0.12f);
    }
    repaint();
}

void PitchView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r, 6.0f);
    r.reduce (10.0f, 6.0f);
    {
        auto legend = drawTitle (g, r, "PITCH MONITOR");
        legendItem (g, legend, colours::pitch, "Out");
        legendItem (g, legend, colours::textPrimary.withAlpha (0.8f), "Target", true);
        legendItem (g, legend, colours::formant, "In");
    }
    auto readoutRow = r.removeFromBottom (16.0f);
    auto scale = r.removeFromLeft (40.0f);
    auto plot = r.reduced (2.0f, 2.0f);

    const float lo = centreMidi - 7.5f, hi = centreMidi + 7.5f;
    auto yFor = [&] (float hz) {
        const float midi = 69.0f + 12.0f * std::log2 (hz / 440.0f);
        return juce::jmap (midi, lo, hi, plot.getBottom(), plot.getY());
    };
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    g.setFont (font (9.5f));
    // Natural notes are labelled when a semitone is at least 11 px tall; otherwise only C, E and G
    // (adjacent naturals such as B-C and E-F would overlap).
    const bool dense = plot.getHeight() / (hi - lo) < 11.0f;
    for (int m = (int) std::ceil (lo); m <= (int) std::floor (hi); ++m)
    {
        const float y = juce::jmap ((float) m, lo, hi, plot.getBottom(), plot.getY());
        const int pc = ((m % 12) + 12) % 12;
        const bool natural = std::strlen (names[pc]) == 1;
        g.setColour (colours::panelEdge.withAlpha (natural ? 0.6f : 0.25f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        if (natural && (! dense || pc == 0 || pc == 4 || pc == 7))
        {
            g.setColour (colours::textMuted);
            g.drawText (juce::String (names[((m % 12) + 12) % 12]) + juce::String (m / 12 - 1),
                        scale.withY (y - 6.0f).withHeight (12.0f), juce::Justification::centredRight);
        }
    }

    if (! hasData)
    {
        g.setColour (colours::textMuted);
        g.setFont (font (12.0f));
        g.drawText ("Waiting for audio", plot, juce::Justification::centred);
        return;
    }

    const float dx = plot.getWidth() / (float) (kCapacity - 1);
    auto trace = [&] (auto getter, juce::Colour c, float width, bool dashed) {
        juce::Path p;
        bool open = false;
        for (int k = 0; k < count; ++k)
        {
            const int idx = (writePos - count + k + kCapacity) % kCapacity;
            const float hz = getter (ring[(std::size_t) idx]);
            const float x = plot.getRight() - (float) (count - 1 - k) * dx;
            if (hz <= 0.0f)
            {
                open = false;
                continue;
            }
            const float y = juce::jlimit (plot.getY(), plot.getBottom(), yFor (hz));
            if (! open)
                p.startNewSubPath (x, y);
            else
                p.lineTo (x, y);
            open = true;
        }
        g.setColour (c);
        if (dashed)
        {
            juce::Path d;
            const float dashes[] = { 4.0f, 3.0f };
            juce::PathStrokeType (width).createDashedStroke (d, p, dashes, 2);
            g.fillPath (d);
        }
        else
        {
            g.strokePath (p, juce::PathStrokeType (width));
        }
    };
    trace ([] (const Point& pt) { return pt.in; }, colours::formant.withAlpha (0.8f), 1.3f, false);
    trace ([] (const Point& pt) { return pt.target; }, colours::textPrimary.withAlpha (0.7f), 1.2f, true);
    trace ([] (const Point& pt) { return pt.out; }, colours::pitch, 2.0f, false);

    juce::String text;
    text << "IN " << formatHz (last.inputF0);
    if (last.inputF0 > 0.0f)
        text << " (" << noteName (last.inputF0) << ")";
    text << "   TARGET " << formatHz (last.targetF0) << "   OUT " << formatHz (last.outputF0);
    if (last.outputF0 > 0.0f && last.targetF0 > 0.0f)
        text << "   ERROR " << (last.pitchErrorCents >= 0.0f ? "+" : "") << juce::String (last.pitchErrorCents, 1) << " ct";
    text << "   CONF " << juce::roundToInt (last.inputConfidence * 100.0f) << " %";
    g.setColour (colours::textSecondary);
    g.setFont (font (10.5f));
    g.drawText (text, readoutRow, juce::Justification::centredLeft);
}

//==================================================================================================
namespace
{
    const char* const kIndicatorHelp[pitch::kNumIndicators] = {
        "Pitch: spread of the output pitch around the target (cents), measured on the output with the input's tracker.",
        "Formants: frame-to-frame motion of the output formants that the input does not have.",
        "Spectral: output spectral flux in excess of the input's (spectral changes created by the processing).",
        "Transients: loss of onset sharpness between input and output.",
        "Phase: amplitude wobble of strong output partials around their expected frequency (phasiness).",
        "Grains: waveform mismatch at the splices of the time-domain engines (PSOLA, granular).",
        "Stereo: change of the inter-channel correlation between input and output.",
    };
    const char* const kRiskNames[6] = { "Shift", "Confidence", "Polyphony", "Transients", "Formants", "Noise" };
} // namespace

ArtifactMonitor::ArtifactMonitor()
{
    setTitle ("Artifact monitor");
}

void ArtifactMonitor::setSnapshot (const pitch::MonitorSnapshot& s, pitch::IntegrityMode mode)
{
    snap = s;
    integrity = mode;
    hasData = true;
    for (int i = 0; i < pitch::kNumIndicators; ++i)
    {
        const float v = juce::jlimit (0.0f, 1.0f, s.indicators[(std::size_t) i]);
        float& d = shown[(std::size_t) i];
        d = v > d ? v : d + (v - d) * 0.2f;
    }
    riskShown += (juce::jlimit (0.0f, 1.0f, s.risk) - riskShown) * 0.3f;
    repaint();
}

juce::Rectangle<float> ArtifactMonitor::indicatorArea() const
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 6.0f);
    r.removeFromTop (20.0f);
    return r.removeFromLeft (r.getWidth() * 0.5f);
}

juce::Rectangle<float> ArtifactMonitor::sideArea() const
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 6.0f);
    r.removeFromTop (20.0f);
    r.removeFromLeft (r.getWidth() * 0.5f);
    return r.withTrimmedLeft (12.0f);
}

juce::String ArtifactMonitor::getTooltip()
{
    const auto p = getMouseXYRelative().toFloat();
    const auto ind = indicatorArea();
    if (ind.contains (p))
    {
        const int row = juce::jlimit (0, pitch::kNumIndicators - 1, (int) ((p.y - ind.getY()) / (ind.getHeight() / (float) pitch::kNumIndicators)));
        return juce::String (kIndicatorHelp[row]) + " 0 = no sign of the problem; the scale is per indicator, not a quality score.";
    }
    return "Risk: prediction of how hard the current material and settings are for the active configuration, from "
           "shift size, pitch confidence, polyphony, transient density, formant motion and noise. It predicts difficulty; "
           "the indicators on the left measure the output. Engine: share of each engine in the output. ZAIC: strategies "
           "Adaptive integrity control has switched on (Assisted only recommends).";
}

void ArtifactMonitor::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r, 6.0f);
    auto inner = r.reduced (10.0f, 6.0f);
    (void) drawTitle (g, inner, "ARTIFACT MONITOR");

    auto ind = indicatorArea();
    const float rowH = ind.getHeight() / (float) pitch::kNumIndicators;
    g.setFont (font (10.5f));
    for (int i = 0; i < pitch::kNumIndicators; ++i)
    {
        auto row = juce::Rectangle<float> (ind.getX(), ind.getY() + rowH * (float) i, ind.getWidth(), rowH);
        g.setColour (colours::textSecondary);
        g.drawText (pitch::kIndicatorNames[(std::size_t) i], row.removeFromLeft (70.0f), juce::Justification::centredLeft);
        auto valueBox = row.removeFromRight (30.0f);
        auto bar = row.withSizeKeepingCentre (row.getWidth(), juce::jmin (8.0f, rowH * 0.55f));
        g.setColour (colours::panelRaised);
        g.fillRoundedRectangle (bar, 2.0f);
        const float v = hasData ? shown[(std::size_t) i] : 0.0f;
        g.setColour (severityColour (v));
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (2.0f, bar.getWidth() * v)), 2.0f);
        g.setColour (colours::textMuted);
        g.drawText (hasData ? juce::String (juce::roundToInt (v * 100.0f)) : juce::String ("--"), valueBox, juce::Justification::centredRight);
    }

    auto side = sideArea();
    // Risk.
    {
        auto row = side.removeFromTop (18.0f);
        g.setColour (colours::textSecondary);
        g.setFont (font (10.5f, true));
        g.drawText ("RISK", row.removeFromLeft (44.0f), juce::Justification::centredLeft);
        auto valueBox = row.removeFromRight (30.0f);
        auto bar = row.withSizeKeepingCentre (row.getWidth(), 9.0f);
        g.setColour (colours::panelRaised);
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (severityColour (riskShown));
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (2.0f, bar.getWidth() * riskShown)), 2.0f);
        g.setColour (colours::textMuted);
        g.setFont (font (10.5f));
        g.drawText (hasData ? juce::String (juce::roundToInt (riskShown * 100.0f)) : juce::String ("--"), valueBox,
                    juce::Justification::centredRight);
    }
    // Risk factors, two columns.
    {
        auto block = side.removeFromTop (juce::jmin (42.0f, side.getHeight() * 0.38f));
        const float colW = block.getWidth() * 0.5f, h = block.getHeight() / 3.0f;
        g.setFont (font (9.5f));
        for (int i = 0; i < 6; ++i)
        {
            auto cell = juce::Rectangle<float> (block.getX() + (float) (i / 3) * colW, block.getY() + (float) (i % 3) * h, colW - 6.0f, h);
            g.setColour (colours::textMuted);
            g.drawText (kRiskNames[i], cell.removeFromLeft (62.0f), juce::Justification::centredLeft);
            auto bar = cell.withSizeKeepingCentre (cell.getWidth(), 4.0f);
            g.setColour (colours::panelRaised);
            g.fillRect (bar);
            const float v = hasData ? juce::jlimit (0.0f, 1.0f, snap.riskParts[(std::size_t) i]) : 0.0f;
            g.setColour (severityColour (v).withAlpha (0.85f));
            g.fillRect (bar.withWidth (bar.getWidth() * v));
        }
    }
    side.removeFromTop (4.0f);
    // Engine blend.
    {
        auto row = side.removeFromTop (16.0f);
        g.setColour (colours::textSecondary);
        g.setFont (font (10.5f, true));
        g.drawText ("ENGINE", row.removeFromLeft (52.0f), juce::Justification::centredLeft);
        auto bar = row.withSizeKeepingCentre (row.getWidth(), 9.0f);
        const float total = juce::jmax (1.0e-6f, snap.weightPv + snap.weightPsola + snap.weightGranular);
        const float parts[3] = { snap.weightPv / total, snap.weightPsola / total, snap.weightGranular / total };
        const juce::Colour cols[3] = { colours::pitch, colours::identity, colours::modulation };
        float x = bar.getX();
        for (int i = 0; i < 3; ++i)
        {
            const float w = hasData ? bar.getWidth() * parts[i] : 0.0f;
            g.setColour (cols[i].withAlpha (0.85f));
            g.fillRect (juce::Rectangle<float> (x, bar.getY(), w, bar.getHeight()));
            x += w;
        }
        g.setColour (colours::panelEdge);
        g.drawRect (bar, 1.0f);
        auto labels = side.removeFromTop (13.0f);
        g.setFont (font (9.5f));
        const char* names[3] = { "PV", "PSOLA", "GRAN" };
        const float cw = labels.getWidth() / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (cols[i]);
            g.drawText (juce::String (names[i]) + " " + (hasData ? juce::String (juce::roundToInt (parts[i] * 100.0f)) + "%" : "--"),
                        labels.removeFromLeft (cw), juce::Justification::centredLeft);
        }
    }
    // ZAIC strategies / recommendation.
    {
        juce::String text = "ZAIC: ";
        if (integrity == pitch::IntegrityMode::Manual)
            text << "manual (no automatic changes)";
        else if (integrity == pitch::IntegrityMode::Assisted)
            text << "recommends " << pitch::algorithmName ((pitch::Algorithm) juce::jlimit (0, pitch::kNumAlgorithms - 1, snap.recommendedAlgorithm));
        else
            text << strategyText (snap.strategies);
        g.setColour (colours::textMuted);
        g.setFont (font (9.5f));
        g.drawFittedText (text, side.toNearestInt(), juce::Justification::topLeft, 2, 0.8f);
    }
}

} // namespace zygote::ui
