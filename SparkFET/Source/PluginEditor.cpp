#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr float kFloorDb = -48.0f;   // bottom of the level scale
constexpr float kGrRange = 24.0f;    // GR scale (dB)

float toDb (float lin) { return lin > 1.0e-6f ? 20.0f * std::log10 (lin) : -120.0f; }

String dbString (float db)
{
    if (db < -99.0f) return "-inf";
    return (db > 0.0f ? "+" : "") + String (db, 1);
}
}

//==============================================================================
FetLookAndFeel::FetLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, ui::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, ui::accent.withAlpha (0.3f));
    setColour (Label::textColourId, ui::dim);
    setColour (TextButton::textColourOffId, ui::dim);
    setColour (TextButton::textColourOnId, Colours::black);
}

void FetLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                       float pos, float startAngle, float endAngle, Slider&)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float radius = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float lw = 4.0f, arcR = radius - lw;

    Path trackPath;
    trackPath.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (ui::track);
    g.strokePath (trackPath, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    Path valuePath;
    valuePath.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
    g.setColour (ui::accent);
    g.strokePath (valuePath, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    const float kr = radius - lw * 2.6f;
    g.setGradientFill (ColourGradient (Colour (0xff34373e), c.x, c.y - kr, Colour (0xff1c1e22), c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

    g.setColour (ui::text);
    g.drawLine ({ c.getPointOnCircumference (kr * 0.3f, angle), c.getPointOnCircumference (kr * 0.85f, angle) }, 2.0f);
}

void FetLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? ui::accent : ui::panel.brighter (highlighted ? 0.15f : 0.05f));
    if (down) g.setColour (ui::accent.darker (0.3f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colours::white.withAlpha (on ? 0.0f : 0.08f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

//==============================================================================
PeakVisualizer::PeakVisualizer (SparkFetProcessor& p) : proc (p)
{
    history.assign (kHistory, {});
    scratch.resize (1024);
    while (proc.popMeterFrames (scratch.data(), (int) scratch.size()) > 0) {}   // drop stale frames
    startTimerHz (60);
}

PeakVisualizer::~PeakVisualizer() { stopTimer(); }

void PeakVisualizer::resetHolds()
{
    inHold = outHold = -100.0f;
    grHold = 0.0f;
}

void PeakVisualizer::mouseDown (const MouseEvent& e)
{
    if (meterArea.contains (e.position))
    {
        resetHolds();
        repaint();
    }
}

void PeakVisualizer::timerCallback()
{
    int n = proc.popMeterFrames (scratch.data(), (int) scratch.size());

   #ifdef SPARK_DEMO   // screenshot builds only: feed a synthetic drum loop when no audio is running
    if (n == 0)
    {
        static fet::FetCompressor demo; static bool init = false; static long t = 0;
        static juce::Random rng (7);
        const double sr = 48000.0;
        if (! init) { demo.prepare (sr); init = true; }
        fet::Params dp;
        dp.inputDb = proc.apvts.getRawParameterValue ("input")->load();
        dp.outputDb = proc.apvts.getRawParameterValue ("output")->load();
        dp.attackUs = proc.apvts.getRawParameterValue ("attack")->load();
        dp.releaseMs = proc.apvts.getRawParameterValue ("release")->load();
        dp.ratioIdx = (int) proc.apvts.getRawParameterValue ("ratio")->load();
        demo.setParams (dp);
        float buf[2][800];
        for (int i = 0; i < 800; ++i, ++t)
        {
            const double beat = (double) (t % 24000) / sr, half = (double) ((t + 12000) % 24000) / sr;
            const bool snare = ((t / 24000) % 2) == 1;
            float s = 0.7f * (float) std::sin (2.0 * 3.14159 * 55.0 * beat) * (float) std::exp (-beat * 9.0);
            if (snare) s += 0.45f * (rng.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-beat * 14.0);
            s += 0.12f * (rng.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-half * 40.0);
            s += 0.05f * (float) std::sin (2.0 * 3.14159 * 220.0 * (double) t / sr);
            buf[0][i] = buf[1][i] = s;
        }
        n = 0;
        demo.process (buf[0], buf[1], 800, [&] (const fet::MeterFrame& f) { scratch[(size_t) n++] = f; });
    }
   #endif

    if (n == 0) return;

    for (int i = 0; i < n; ++i)
    {
        const auto& f = scratch[(size_t) i];
        history[(size_t) writeIdx] = f;
        writeIdx = (writeIdx + 1) % kHistory;

        const float fi = toDb (f.inPeak), fo = toDb (f.outPeak);
        inDb  = jmax (fi, inDb - 0.35f);           // ~35 dB/s fall
        outDb = jmax (fo, outDb - 0.35f);
        grBar = jmax (f.grDb, grBar - 0.6f);
        inHold  = jmax (inHold, fi);
        outHold = jmax (outHold, fo);
        grHold  = jmax (grHold, f.grDb);
    }
    repaint();
}

void PeakVisualizer::paint (Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    meterArea = area.removeFromRight (156.0f).withTrimmedLeft (10.0f);
    drawGraph (g, area);
    drawMeters (g, meterArea);
}

void PeakVisualizer::drawGraph (Graphics& g, Rectangle<float> area)
{
    g.setColour (ui::plotBg);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (area, 10.0f, 1.0f);

    auto plot = area.reduced (12.0f, 14.0f);
    auto labels = plot.removeFromRight (34.0f);
    const float top = plot.getY(), h = plot.getHeight();

    auto dbToY   = [&] (float db) { return top + jlimit (0.0f, 1.0f, db / kFloorDb) * h; };
    auto grToY   = [&] (float gr) { return top + jlimit (0.0f, 1.0f, gr / kGrRange) * h * 0.55f; };

    // Grid + level labels
    g.setFont (FontOptions (10.5f));
    for (float db : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f })
    {
        const float y = dbToY (db);
        g.setColour (Colours::white.withAlpha (db > -0.5f ? 0.12f : 0.05f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (ui::dim);
        g.drawText (String ((int) db), labels.withY (y - 7.0f).withHeight (14.0f), Justification::centredRight);
    }

    // Threshold line (where the input starts getting compressed)
    const float inputDb = proc.apvts.getRawParameterValue ("input")->load();
    const float thr = fet::FetCompressor::kThresholdDb - inputDb;
    if (thr <= 0.0f && thr >= kFloorDb)
    {
        const float y = dbToY (thr);
        Path dashed; dashed.startNewSubPath (plot.getX(), y); dashed.lineTo (plot.getRight(), y);
        const float dashes[] = { 5.0f, 4.0f };
        PathStrokeType (1.0f).createDashedStroke (dashed, dashed, dashes, 2);
        g.setColour (ui::accent.withAlpha (0.55f));
        g.fillPath (dashed);
        g.setFont (FontOptions (10.0f, Font::bold));
        g.drawText ("THRESHOLD " + String (thr, 1), plot.getX() + 6.0f, y - 14.0f, 140.0f, 12.0f, Justification::left);
    }

    // History paths (oldest on the left, newest on the right)
    const float dx = plot.getWidth() / (float) (kHistory - 1);
    Path inFill, outFill, outLine, grFill, grLine;
    inFill.startNewSubPath (plot.getX(), plot.getBottom());
    outFill.startNewSubPath (plot.getX(), plot.getBottom());
    grFill.startNewSubPath (plot.getX(), top);

    for (int i = 0; i < kHistory; ++i)
    {
        const auto& f = history[(size_t) ((writeIdx + i) % kHistory)];
        const float x = plot.getX() + (float) i * dx;
        const float yIn = dbToY (toDb (f.inPeak)), yOut = dbToY (toDb (f.outPeak)), yGr = grToY (f.grDb);

        inFill.lineTo (x, yIn);
        outFill.lineTo (x, yOut);
        grFill.lineTo (x, yGr);
        if (i == 0) { outLine.startNewSubPath (x, yOut); grLine.startNewSubPath (x, yGr); }
        else        { outLine.lineTo (x, yOut);          grLine.lineTo (x, yGr); }
    }
    inFill.lineTo (plot.getRight(), plot.getBottom());  inFill.closeSubPath();
    outFill.lineTo (plot.getRight(), plot.getBottom()); outFill.closeSubPath();
    grFill.lineTo (plot.getRight(), top);               grFill.closeSubPath();

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());

    g.setColour (ui::input.withAlpha (0.22f));
    g.fillPath (inFill);

    g.setGradientFill (ColourGradient (ui::accent.withAlpha (0.55f), 0, top, ui::accent.withAlpha (0.12f), 0, plot.getBottom(), false));
    g.fillPath (outFill);
    g.setColour (ui::accent);
    g.strokePath (outLine, PathStrokeType (1.3f));

    g.setColour (ui::gr.withAlpha (0.12f));
    g.fillPath (grFill);
    g.setColour (ui::gr);
    g.strokePath (grLine, PathStrokeType (1.6f));

    g.restoreState();

    // Legend
    auto legend = plot.withHeight (16.0f).withTrimmedLeft (6.0f).translated (0.0f, 2.0f);
    auto item = [&] (Colour c, const String& name)
    {
        g.setColour (c);
        g.fillRoundedRectangle (legend.getX(), legend.getCentreY() - 4.0f, 8.0f, 8.0f, 2.0f);
        g.setColour (ui::text.withAlpha (0.8f));
        g.setFont (FontOptions (11.0f));
        g.drawText (name, legend.withTrimmedLeft (13.0f), Justification::centredLeft);
        legend.removeFromLeft (13.0f + (float) name.length() * 7.0f + 14.0f);
    };
    legend = legend.withX (plot.getRight() - 230.0f).withWidth (230.0f);
    item (ui::input, "Input");
    item (ui::accent, "Output");
    item (ui::gr, "Gain reduction");
}

void PeakVisualizer::drawMeters (Graphics& g, Rectangle<float> area)
{
    g.setColour (ui::plotBg);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (area, 10.0f, 1.0f);

    auto inner = area.reduced (10.0f, 12.0f);
    auto footer = inner.removeFromBottom (44.0f);
    const float colW = inner.getWidth() / 3.0f;

    struct Col { const char* name; Colour colour; float value; float hold; bool fromTop; };
    const Col cols[] = { { "IN",  ui::input,  inDb,  inHold,  false },
                         { "GR",  ui::gr,     grBar, grHold,  true  },
                         { "OUT", ui::accent, outDb, outHold, false } };

    for (int i = 0; i < 3; ++i)
    {
        const auto& c = cols[i];
        auto col  = inner.withX (inner.getX() + colW * (float) i).withWidth (colW);
        auto foot = footer.withX (col.getX()).withWidth (colW);
        auto bar  = col.withSizeKeepingCentre (16.0f, col.getHeight());

        g.setColour (ui::track.withAlpha (0.6f));
        g.fillRoundedRectangle (bar, 3.0f);

        float frac, holdFrac;
        if (c.fromTop) { frac = jlimit (0.0f, 1.0f, c.value / kGrRange); holdFrac = jlimit (0.0f, 1.0f, c.hold / kGrRange); }
        else           { frac = jlimit (0.0f, 1.0f, 1.0f - c.value / kFloorDb); holdFrac = jlimit (0.0f, 1.0f, 1.0f - c.hold / kFloorDb); }

        auto fill = c.fromTop ? bar.withHeight (bar.getHeight() * frac)
                              : bar.withTrimmedTop (bar.getHeight() * (1.0f - frac));
        const bool clip = ! c.fromTop && c.value > -0.1f;
        g.setColour (clip ? ui::gr : c.colour);
        g.fillRoundedRectangle (fill, 3.0f);

        const float hy = c.fromTop ? bar.getY() + bar.getHeight() * holdFrac
                                   : bar.getBottom() - bar.getHeight() * holdFrac;
        if (holdFrac > 0.0f)
        {
            g.setColour (Colours::white.withAlpha (0.85f));
            g.fillRect (bar.getX(), hy - 1.0f, bar.getWidth(), 2.0f);
        }

        g.setColour (ui::dim);
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (c.name, foot.removeFromTop (16.0f), Justification::centred);

        const String holdText = c.fromTop ? (c.hold > 0.05f ? "-" + String (c.hold, 1) : "0.0") : dbString (c.hold);
        const bool holdClip = ! c.fromTop && c.hold > 0.0f;
        g.setColour (holdClip ? ui::gr : ui::text);
        g.setFont (FontOptions (12.5f, Font::bold));
        g.drawText (holdText, foot.removeFromTop (16.0f), Justification::centred);
    }

    g.setColour (ui::dim.withAlpha (0.7f));
    g.setFont (FontOptions (9.5f));
    g.drawText ("click to reset peaks", footer.withTrimmedTop (32.0f), Justification::centred);
}

//==============================================================================
SparkFetEditor::SparkFetEditor (SparkFetProcessor& p)
    : AudioProcessorEditor (&p), proc (p), visualizer (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (visualizer);

    const char* ids[]   = { "input", "output", "attack", "release", "mix" };
    const char* names[] = { "INPUT", "OUTPUT", "ATTACK", "RELEASE", "MIX" };

    for (int i = 0; i < 5; ++i)
    {
        auto& k = knobs[i];
        k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
        k.slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        k.slider.setColour (Slider::textBoxTextColourId, ui::text);
        addAndMakeVisible (k.slider);
        k.attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, ids[i], k.slider);

        k.label.setText (names[i], dontSendNotification);
        k.label.setJustificationType (Justification::centred);
        k.label.setFont (FontOptions (11.0f, Font::bold));
        addAndMakeVisible (k.label);
    }

    const char* ratioNames[] = { "4", "8", "12", "20", "ALL" };
    for (int i = 0; i < 5; ++i)
    {
        ratioButtons[i].setButtonText (ratioNames[i]);
        ratioButtons[i].onClick = [this, i] { setRatio (i); };
        addAndMakeVisible (ratioButtons[i]);
    }
    ratioLabel.setText ("RATIO", dontSendNotification);
    ratioLabel.setFont (FontOptions (11.0f, Font::bold));
    ratioLabel.setJustificationType (Justification::centredLeft);
    addAndMakeVisible (ratioLabel);

    timerCallback();
    startTimerHz (15);
    setSize (880, 600);
}

SparkFetEditor::~SparkFetEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SparkFetEditor::setRatio (int index)
{
    if (auto* param = proc.apvts.getParameter ("ratio"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
        param->endChangeGesture();
    }
    timerCallback();
}

void SparkFetEditor::timerCallback()
{
    const int current = (int) proc.apvts.getRawParameterValue ("ratio")->load();
    for (int i = 0; i < 5; ++i)
        ratioButtons[i].setToggleState (i == current, dontSendNotification);
}

void SparkFetEditor::paint (Graphics& g)
{
    g.fillAll (ui::bg);

    auto header = getLocalBounds().removeFromTop (54).reduced (20, 0);
    g.setColour (ui::text);
    g.setFont (FontOptions (21.0f, Font::bold));
    g.drawText ("SPARK FET", header, Justification::centredLeft);
    g.setColour (ui::accent);
    g.setFont (FontOptions (12.0f, Font::bold));
    g.drawText ("FET COMPRESSOR", header.withTrimmedLeft (128), Justification::centredLeft);
    g.setColour (ui::dim);
    g.setFont (FontOptions (12.0f));
    g.drawText ("turn INPUT up to compress harder", header, Justification::centredRight);

    auto controls = getLocalBounds().removeFromBottom (210).reduced (16, 10).toFloat();
    g.setColour (ui::panel);
    g.fillRoundedRectangle (controls, 12.0f);
}

void SparkFetEditor::resized()
{
    auto b = getLocalBounds();
    b.removeFromTop (54);
    auto controls = b.removeFromBottom (210).reduced (16, 10);
    visualizer.setBounds (b.reduced (16, 0).withTrimmedBottom (6));

    auto inner = controls.reduced (14, 10);
    auto ratioRow = inner.removeFromBottom (40);
    ratioLabel.setBounds (ratioRow.removeFromLeft (70));
    const int bw = jmin (90, ratioRow.getWidth() / 5);
    for (auto& rb : ratioButtons)
        rb.setBounds (ratioRow.removeFromLeft (bw).reduced (3, 2));

    const int w = inner.getWidth() / 5;
    for (auto& k : knobs)
    {
        auto cell = inner.removeFromLeft (w);
        k.label.setBounds (cell.removeFromTop (16));
        k.slider.setBounds (cell);
    }
}
