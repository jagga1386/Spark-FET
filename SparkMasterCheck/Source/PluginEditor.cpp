#include "PluginEditor.h"

using namespace juce;

namespace
{
String fmt (float v, int decimals = 1)
{
    if (v < -150.0f) return "--";
    return String (v, decimals);
}

String signedFmt (float v) { return (v > 0.04f ? "+" : "") + String (v, 1); }

// "-14" for whole numbers, "-8.1" otherwise (juce::String (x, 0) would print every digit)
String lufsText (float v) { return std::abs (v - std::round (v)) < 0.05f ? String ((int) std::round (v)) : String (v, 1); }

int currentTarget (MasterCheckProcessor& p) { return jlimit (0, mc::kNumTargets - 1, (int) p.apvts.getRawParameterValue ("target")->load()); }
}

//==============================================================================
MasterLookAndFeel::MasterLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, ui::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, ui::accent.withAlpha (0.3f));
    setColour (Label::textColourId, ui::dim);
    setColour (TextButton::textColourOffId, ui::dim);
    setColour (TextButton::textColourOnId, Colours::black);
}

void MasterLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                          float pos, float startAngle, float endAngle, Slider&)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float radius = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float lw = 4.0f, arcR = radius - lw;

    Path tr; tr.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (ui::track);
    g.strokePath (tr, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    Path va; va.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
    g.setColour (ui::accent);
    g.strokePath (va, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    const float kr = radius - lw * 2.6f;
    g.setGradientFill (ColourGradient (Colour (0xff30353e), c.x, c.y - kr, Colour (0xff1a1d22), c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (ui::text);
    g.drawLine ({ c.getPointOnCircumference (kr * 0.3f, angle), c.getPointOnCircumference (kr * 0.85f, angle) }, 2.0f);
}

void MasterLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const bool on = b.getToggleState();
    const bool primary = (bool) b.getProperties()["primary"];
    Colour fill = on ? ui::accent : ui::panel.brighter (highlighted ? 0.18f : 0.07f);
    if (primary && b.isEnabled()) fill = highlighted ? ui::accent.brighter (0.15f) : ui::accent;
    if (! b.isEnabled()) fill = ui::panel;
    if (down) fill = ui::accent.darker (0.3f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (Colours::white.withAlpha (on || primary ? 0.0f : 0.08f));
    g.drawRoundedRectangle (r, 7.0f, 1.0f);
}

//==============================================================================
void ReadoutPanel::paint (Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (ui::plot);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (area, 10.0f, 1.0f);

    auto r = area.reduced (16.0f, 12.0f);
    const bool valid = proc.integratedValid.load();

    g.setColour (ui::dim);
    g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("INTEGRATED", r.removeFromTop (16.0f), Justification::centredLeft);

    auto big = r.removeFromTop (54.0f);
    g.setColour (valid ? verdict.loudColour : ui::dim);
    g.setFont (FontOptions (46.0f, Font::bold));
    const String iv = valid ? String (proc.integrated.load(), 1) : "--.-";
    g.drawText (iv, big, Justification::centredLeft);
    g.setColour (ui::dim);
    g.setFont (FontOptions (13.0f, Font::bold));
    g.drawText ("LUFS", big.withTrimmedLeft (GlyphArrangement::getStringWidth (FontOptions (46.0f, Font::bold), iv) + 8.0f),
                Justification::bottomLeft);

    g.setColour (valid ? verdict.loudColour : ui::dim);
    g.setFont (FontOptions (12.5f, Font::bold));
    g.drawFittedText (verdict.loudText, r.removeFromTop (32.0f).toNearestInt(), Justification::topLeft, 2);

    r.removeFromTop (6.0f);
    auto grid = r.removeFromTop (116.0f);
    auto cell = [&] (Rectangle<float> c, const String& name, const String& value, const String& unit, Colour col)
    {
        g.setColour (ui::dim);
        g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText (name, c.removeFromTop (15.0f), Justification::centredLeft);
        g.setColour (col);
        g.setFont (FontOptions (22.0f, Font::bold));
        g.drawText (value, c.removeFromTop (26.0f), Justification::centredLeft);
        g.setColour (ui::dim);
        g.setFont (FontOptions (10.0f));
        g.drawText (unit, c.removeFromTop (12.0f), Justification::centredLeft);
    };
    auto row1 = grid.removeFromTop (58.0f), row2 = grid;
    const float hw = row1.getWidth() / 2.0f;
    cell (row1.removeFromLeft (hw), "SHORT-TERM", fmt (proc.shortTerm.load()), "LUFS  (3 s)", ui::text);
    cell (row1, "MOMENTARY", fmt (proc.momentary.load()), "LUFS  (0.4 s)", ui::text);
    cell (row2.removeFromLeft (hw), "TRUE PEAK MAX", fmt (proc.truePeakMax.load()), "dBTP", verdict.peakColour);
    cell (row2, "LOUDNESS RANGE", valid ? String (proc.lra.load(), 1) : "--", "LU", ui::text);

    r.removeFromTop (8.0f);
    g.setColour (verdict.peakColour);
    g.setFont (FontOptions (12.0f, Font::bold));
    g.drawFittedText (verdict.peakText, r.removeFromTop (30.0f).toNearestInt(), Justification::topLeft, 2);

    // Phase correlation
    auto phase = r.removeFromBottom (34.0f);
    g.setColour (ui::dim);
    g.setFont (FontOptions (10.5f, Font::bold));
    g.drawText ("PHASE", phase.removeFromTop (14.0f), Justification::centredLeft);
    auto barArea = phase.withTrimmedTop (4.0f).withHeight (8.0f);
    g.setColour (ui::track);
    g.fillRoundedRectangle (barArea, 4.0f);
    const float corr = jlimit (-1.0f, 1.0f, proc.correlation.load());
    const float cx = barArea.getCentreX(), px = barArea.getX() + (corr + 1.0f) * 0.5f * barArea.getWidth();
    g.setColour (corr < 0.0f ? ui::bad : (corr < 0.3f ? ui::warn : ui::good));
    g.fillRoundedRectangle (Rectangle<float> (jmin (cx, px), barArea.getY(), std::abs (px - cx) + 2.0f, barArea.getHeight()), 4.0f);
    g.setColour (ui::dim);
    g.setFont (FontOptions (9.5f));
    g.drawText ("-1", barArea.translated (0, 9).withHeight (12), Justification::centredLeft);
    g.drawText ("0",  barArea.translated (0, 9).withHeight (12), Justification::centred);
    g.drawText ("+1", barArea.translated (0, 9).withHeight (12), Justification::centredRight);

    // Hint
    g.setColour (ui::text.withAlpha (0.85f));
    g.setFont (FontOptions (12.0f));
    g.drawFittedText (verdict.hint, r.toNearestInt(), Justification::topLeft, 3);
}

//==============================================================================
HistoryGraph::HistoryGraph (MasterCheckProcessor& p) : proc (p)
{
    ring.assign (kFrames, {});
}

void HistoryGraph::addFrames (const HistoryFrame* f, int n)
{
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) writeIdx] = f[i];
        writeIdx = (writeIdx + 1) % kFrames;
    }
}

void HistoryGraph::paint (Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (ui::plot);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (area, 10.0f, 1.0f);

    auto plot = area.reduced (12.0f, 14.0f);
    auto labels = plot.removeFromLeft (30.0f);
    plot.removeFromBottom (14.0f);
    constexpr float top = -3.0f, bottom = -45.0f;
    auto yFor = [&] (float l) { return plot.getY() + jlimit (0.0f, 1.0f, (top - l) / (top - bottom)) * plot.getHeight(); };

    const int t = currentTarget (proc);
    const auto target = mc::getTarget (t, proc.referenceLufs(), proc.referenceName());
    const float tpLimit = mc::truePeakLimitFor (t, proc.integrated.load(), proc.integratedValid.load());

    // grid
    g.setFont (FontOptions (10.0f));
    for (float l = -6.0f; l >= bottom; l -= 6.0f)
    {
        const float y = yFor (l);
        g.setColour (Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (ui::dim);
        g.drawText (String ((int) l), labels.withY (y - 7.0f).withHeight (14.0f), Justification::centredRight);
    }
    for (int s = 0; s <= 60; s += 10)
    {
        const float x = plot.getRight() - plot.getWidth() * (float) s / 60.0f;
        g.setColour (Colours::white.withAlpha (0.04f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (ui::dim);
        g.drawText (s == 0 ? "now" : "-" + String (s) + "s", Rectangle<float> (x - 22.0f, plot.getBottom() + 2.0f, 44.0f, 12.0f), Justification::centred);
    }

    // target zone
    const float ty = yFor (target.lufs);
    if (target.upperLimitOnly)
    {
        g.setColour (ui::bad.withAlpha (0.07f));
        g.fillRect (Rectangle<float> (plot.getX(), plot.getY(), plot.getWidth(), ty - plot.getY()));
    }
    else
    {
        const float y1 = yFor (target.lufs + 1.0f), y2 = yFor (target.lufs - 1.0f);
        g.setColour (ui::good.withAlpha (0.08f));
        g.fillRect (Rectangle<float> (plot.getX(), y1, plot.getWidth(), y2 - y1));
    }
    {
        Path dashed; dashed.startNewSubPath (plot.getX(), ty); dashed.lineTo (plot.getRight(), ty);
        const float dashes[] = { 6.0f, 4.0f };
        PathStrokeType (1.2f).createDashedStroke (dashed, dashed, dashes, 2);
        g.setColour (ui::good.withAlpha (0.8f));
        g.fillPath (dashed);
        g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText ("TARGET " + lufsText (target.lufs) + " LUFS", plot.getX() + 6.0f, target.lufs > -10.0f ? ty + 3.0f : ty - 15.0f, 160.0f, 13.0f, Justification::left);
    }

    // integrated line
    if (proc.integratedValid.load())
    {
        const float iy = yFor (proc.integrated.load());
        g.setColour (ui::text.withAlpha (0.6f));
        g.drawHorizontalLine ((int) iy, plot.getX(), plot.getRight());
        g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText ("INTEGRATED", plot.getRight() - 96.0f, iy - 15.0f, 90.0f, 13.0f, Justification::right);
    }

    // curves
    const float dx = plot.getWidth() / (float) (kFrames - 1);
    Path mFill, sLine, grLine;
    bool sStarted = false;
    mFill.startNewSubPath (plot.getX(), plot.getBottom());
    for (int i = 0; i < kFrames; ++i)
    {
        const auto& f = ring[(size_t) ((writeIdx + i) % kFrames)];
        const float x = plot.getX() + (float) i * dx;
        mFill.lineTo (x, f.momentary < -150.0f ? plot.getBottom() : yFor (f.momentary));
        if (f.shortTerm > -150.0f)
        {
            if (! sStarted) { sLine.startNewSubPath (x, yFor (f.shortTerm)); sStarted = true; }
            else sLine.lineTo (x, yFor (f.shortTerm));
        }
        const float gy = plot.getY() + jlimit (0.0f, 1.0f, f.grDb / 12.0f) * plot.getHeight() * 0.3f;
        if (i == 0) grLine.startNewSubPath (x, gy); else grLine.lineTo (x, gy);
    }
    mFill.lineTo (plot.getRight(), plot.getBottom());
    mFill.closeSubPath();

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());
    g.setColour (ui::accent.withAlpha (0.12f));
    g.fillPath (mFill);
    g.setColour (ui::accent);
    g.strokePath (sLine, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (ui::warn.withAlpha (0.8f));
    g.strokePath (grLine, PathStrokeType (1.3f));

    // true-peak overs as red ticks along the top
    for (int i = 0; i < kFrames; ++i)
    {
        const auto& f = ring[(size_t) ((writeIdx + i) % kFrames)];
        if (f.truePeakDb > tpLimit + 0.05f)
        {
            g.setColour (ui::bad);
            g.fillRect (plot.getX() + (float) i * dx - 1.0f, plot.getY(), 2.5f, 7.0f);
        }
    }
    g.restoreState();

    // legend
    auto legend = Rectangle<float> (plot.getRight() - 300.0f, plot.getBottom() - 18.0f, 300.0f, 14.0f);
    auto item = [&] (Colour c, const String& name, float w)
    {
        g.setColour (c);
        g.fillRoundedRectangle (legend.getX(), legend.getCentreY() - 4.0f, 8.0f, 8.0f, 2.0f);
        g.setColour (ui::text.withAlpha (0.75f));
        g.setFont (FontOptions (10.5f));
        g.drawText (name, legend.withTrimmedLeft (12.0f), Justification::centredLeft);
        legend.removeFromLeft (w);
    };
    item (ui::accent, "Short-term", 78.0f);
    item (ui::accent.withAlpha (0.35f), "Momentary", 78.0f);
    item (ui::warn, "Limiter GR", 72.0f);
    item (ui::bad, "TP over", 60.0f);
}

//==============================================================================
void PeakBars::update()
{
    tpDisplay = jmax (proc.truePeakNow.load(), tpDisplay - 1.2f);
    grDisplay = jmax (proc.grNow.load(), grDisplay - 0.5f);
}

void PeakBars::paint (Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (ui::plot);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (area, 10.0f, 1.0f);

    auto inner = area.reduced (8.0f, 12.0f);
    auto footer = inner.removeFromBottom (36.0f);
    const float colW = inner.getWidth() / 2.0f;
    const float ceiling = proc.apvts.getRawParameterValue ("ceiling")->load();
    const float tpMax = proc.truePeakMax.load();

    // TP bar: -30 .. +3 dBTP
    {
        auto col = inner.withWidth (colW);
        auto bar = col.withSizeKeepingCentre (14.0f, col.getHeight());
        auto yFor = [&] (float db) { return bar.getBottom() - jlimit (0.0f, 1.0f, (db + 30.0f) / 33.0f) * bar.getHeight(); };
        g.setColour (ui::track.withAlpha (0.6f));
        g.fillRoundedRectangle (bar, 3.0f);
        const float y = yFor (tpDisplay);
        g.setColour (tpDisplay > ceiling + 0.05f ? ui::bad : ui::accent);
        g.fillRoundedRectangle (bar.withTop (y), 3.0f);
        g.setColour (ui::warn);
        g.fillRect (bar.getX() - 4.0f, yFor (ceiling) - 1.0f, bar.getWidth() + 8.0f, 2.0f);
        if (tpMax > -100.0f)
        {
            g.setColour (Colours::white.withAlpha (0.85f));
            g.fillRect (bar.getX(), yFor (tpMax) - 1.0f, bar.getWidth(), 2.0f);
        }
        auto f = footer.withWidth (colW);
        g.setColour (ui::dim);
        g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText ("TP", f.removeFromTop (16.0f), Justification::centred);
        g.setColour (ui::text);
        g.setFont (FontOptions (11.5f, Font::bold));
        g.drawText (fmt (tpDisplay), f, Justification::centred);
    }
    // GR bar: 0 .. 12 dB from the top
    {
        auto col = inner.withX (inner.getX() + colW).withWidth (colW);
        auto bar = col.withSizeKeepingCentre (14.0f, col.getHeight());
        g.setColour (ui::track.withAlpha (0.6f));
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (ui::warn);
        g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * jlimit (0.0f, 1.0f, grDisplay / 12.0f)), 3.0f);
        auto f = footer.withX (col.getX()).withWidth (colW);
        g.setColour (ui::dim);
        g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText ("GR", f.removeFromTop (16.0f), Justification::centred);
        g.setColour (ui::text);
        g.setFont (FontOptions (11.5f, Font::bold));
        g.drawText (grDisplay > 0.05f ? "-" + String (grDisplay, 1) : "0.0", f, Justification::centred);
    }
}

//==============================================================================
void ReferenceInfo::paint (Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (dragHover ? ui::refCol.withAlpha (0.15f) : ui::plot);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (dragHover ? ui::refCol : Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (area, 10.0f, dragHover ? 2.0f : 1.0f);

    auto r = area.reduced (14.0f, 10.0f);
    g.setColour (ui::refCol);
    g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("REFERENCE TRACK", r.removeFromTop (15.0f), Justification::centredLeft);

    const auto status = proc.getRefStatus();
    const auto* ref = proc.getReference();

    if (status == MasterCheckProcessor::RefStatus::Loading)
    {
        g.setColour (ui::text);
        g.setFont (FontOptions (15.0f, Font::bold));
        g.drawText ("Analysing...", r.removeFromTop (24.0f), Justification::centredLeft);
        return;
    }
    if (status == MasterCheckProcessor::RefStatus::Error)
    {
        g.setColour (ui::bad);
        g.setFont (FontOptions (12.5f, Font::bold));
        g.drawFittedText (proc.getRefError(), r.removeFromTop (40.0f).toNearestInt(), Justification::topLeft, 2);
        return;
    }
    if (ref == nullptr)
    {
        g.setColour (ui::text.withAlpha (0.85f));
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText ("Drop a song here", r.removeFromTop (22.0f), Justification::centredLeft);
        g.setColour (ui::dim);
        g.setFont (FontOptions (11.5f));
        g.drawFittedText ("WAV, AIFF, FLAC or MP3: a finished track whose sound you want to match.",
                          r.removeFromTop (34.0f).toNearestInt(), Justification::topLeft, 2);
        return;
    }

    g.setColour (ui::text);
    g.setFont (FontOptions (15.0f, Font::bold));
    g.drawFittedText (ref->name, r.removeFromTop (22.0f).toNearestInt(), Justification::centredLeft, 1);

    const String stats = String (ref->integrated, 1) + " LUFS   " + String (ref->truePeak, 1) + " dBTP   LRA " + String (ref->lra, 1);
    g.setColour (ui::refCol);
    g.setFont (FontOptions (12.5f, Font::bold));
    g.drawText (stats, r.removeFromTop (18.0f), Justification::centredLeft);

    const int mins = (int) ref->seconds / 60, secs = (int) ref->seconds % 60;
    String sub = String (mins) + ":" + String (secs).paddedLeft ('0', 2) + (ref->truncated ? " (first 8 min analysed)" : "");
    if (proc.apvts.getRawParameterValue ("listenref")->load() > 0.5f)
        sub = "Hearing the reference at " + signedFmt (proc.listenGainDb()) + " dB (matched to your loudness)";
    g.setColour (ui::dim);
    g.setFont (FontOptions (11.5f));
    g.drawText (sub, r.removeFromTop (16.0f), Justification::centredLeft);
}

//==============================================================================
void SpectrumCompare::paint (Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (ui::plot);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (area, 10.0f, 1.0f);

    auto plot = area.reduced (12.0f, 10.0f);
    auto title = plot.removeFromTop (16.0f);
    plot.removeFromBottom (12.0f);
    auto labels = plot.removeFromLeft (24.0f);
    constexpr float range = 18.0f;
    const float lmin = std::log10 (25.0f), lmax = std::log10 (16000.0f);
    auto xFor = [&] (double f) { return plot.getX() + (float) ((std::log10 (f) - lmin) / (lmax - lmin)) * plot.getWidth(); };
    auto yFor = [&] (double db) { return plot.getCentreY() - (float) jlimit (-(double) range, (double) range, db) / range * plot.getHeight() * 0.5f; };

    g.setColour (ui::dim);
    g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("TONAL BALANCE", title, Justification::centredLeft);

    g.setFont (FontOptions (9.5f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        const float x = xFor (f);
        g.setColour (Colours::white.withAlpha (0.05f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (ui::dim);
        g.drawText (f >= 1000.0 ? String ((int) (f / 1000.0)) + "k" : String ((int) f),
                    Rectangle<float> (x - 16.0f, plot.getBottom() + 1.0f, 32.0f, 11.0f), Justification::centred);
    }
    for (float db : { -12.0f, 0.0f, 12.0f })
    {
        const float y = yFor (db);
        g.setColour (Colours::white.withAlpha (std::abs (db) < 0.01f ? 0.13f : 0.05f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (ui::dim);
        g.drawText ((db > 0 ? "+" : "") + String ((int) db), labels.withY (y - 6.0f).withHeight (12.0f), Justification::centredRight);
    }

    const auto* ref = proc.getReference();
    const double mixSecs = proc.mixSecondsAnalysed();

    auto bandCurve = [&] (const std::array<float, mc::spec::kBands>& v)
    {
        Path p;
        for (int b = 0; b < mc::spec::kBands; ++b)
        {
            const float x = xFor (mc::spec::centre (b)), y = yFor (v[(size_t) b]);
            if (b == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());

    if (ref != nullptr)
    {
        g.setColour (ui::refCol);
        g.strokePath (bandCurve (ref->spectrum), PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    if (mixSecs > 1.0)
    {
        g.setColour (ui::accent);
        g.strokePath (bandCurve (proc.getMixSpectrum()), PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // Match EQ curve (what's currently applied)
    const bool eqOn = proc.apvts.getRawParameterValue ("eqon")->load() > 0.5f;
    const float amount = proc.apvts.getRawParameterValue ("eqamount")->load() * 0.01f;
    float gains[mc::MatchEq::kBands];
    bool any = false;
    for (int b = 0; b < mc::MatchEq::kBands; ++b)
    {
        gains[b] = eqOn ? proc.learnedGain (b) * amount : 0.0f;
        any = any || std::abs (proc.learnedGain (b)) > 0.01f;
    }
    if (any)
    {
        Path eq, fill;
        const int steps = (int) plot.getWidth();
        for (int i = 0; i <= steps; ++i)
        {
            const double f = std::pow (10.0, lmin + (lmax - lmin) * i / (double) steps);
            const float x = plot.getX() + (float) i, y = yFor (mc::MatchEq::responseDb (gains, f));
            if (i == 0) { eq.startNewSubPath (x, y); fill.startNewSubPath (x, yFor (0.0)); }
            else eq.lineTo (x, y);
            fill.lineTo (x, y);
        }
        fill.lineTo (plot.getRight(), yFor (0.0));
        fill.closeSubPath();
        g.setColour (ui::warn.withAlpha (eqOn ? 0.15f : 0.05f));
        g.fillPath (fill);
        g.setColour (ui::warn.withAlpha (eqOn ? 1.0f : 0.35f));
        g.strokePath (eq, PathStrokeType (1.6f));

        if (eqOn && mixSecs > 1.0)   // what your mix becomes with the EQ applied
        {
            const auto& mix = proc.getMixSpectrum();
            std::array<float, mc::spec::kBands> after {};
            for (int b = 0; b < mc::spec::kBands; ++b)
                after[(size_t) b] = mix[(size_t) b] + (float) mc::MatchEq::responseDb (gains, mc::spec::centre (b));
            Path dashed;
            const float dashes[] = { 4.0f, 3.0f };
            PathStrokeType (1.6f).createDashedStroke (dashed, bandCurve (after), dashes, 2);
            g.setColour (ui::accent.withAlpha (0.9f));
            g.fillPath (dashed);
        }
    }
    g.restoreState();

    // status line / legend
    String status;
    if (ref == nullptr)            status = "Load a reference to compare";
    else if (mixSecs < 8.0)        status = "Play your song: analysed " + String ((int) mixSecs) + " / 8 s";
    g.setFont (FontOptions (10.5f));
    if (status.isNotEmpty())
    {
        g.setColour (ui::text.withAlpha (0.75f));
        g.drawText (status, title, Justification::centredRight);
    }
    else
    {
        auto legend = title.withTrimmedLeft (title.getWidth() - 330.0f);
        auto item = [&] (Colour c, const String& name, float w)
        {
            g.setColour (c);
            g.fillRoundedRectangle (legend.getX(), legend.getCentreY() - 4.0f, 8.0f, 8.0f, 2.0f);
            g.setColour (ui::text.withAlpha (0.75f));
            g.drawText (name, legend.withTrimmedLeft (12.0f), Justification::centredLeft);
            legend.removeFromLeft (w);
        };
        item (ui::refCol, "Reference", 80.0f);
        item (ui::accent, "Your mix", 72.0f);
        item (ui::accent.withAlpha (0.5f), "After EQ", 76.0f);
        item (ui::warn, "Match EQ", 70.0f);
    }
}

//==============================================================================
MasterCheckEditor::MasterCheckEditor (MasterCheckProcessor& p)
    : AudioProcessorEditor (&p), proc (p), readout (p), graph (p), bars (p), refInfo (p), spectrum (p)
{
    setLookAndFeel (&lnf);
    for (auto* c : { (Component*) &readout, (Component*) &graph, (Component*) &bars, (Component*) &refInfo, (Component*) &spectrum })
        addAndMakeVisible (c);

    for (int i = 0; i < mc::kNumTargets; ++i)
    {
        targetButtons[i].setButtonText (mc::targetButtonName (i));
        targetButtons[i].onClick = [this, i] { selectTarget (i); };
        addAndMakeVisible (targetButtons[i]);
    }

    setupKnob (knobs[0], "input", "INPUT GAIN");
    setupKnob (knobs[1], "ceiling", "CEILING");
    setupKnob (knobs[2], "release", "RELEASE");
    setupKnob (eqAmount, "eqamount", "AMOUNT");
    eqAmount.slider.setTextBoxStyle (Slider::TextBoxRight, false, 50, 18);

    for (auto* b : { &limitButton, &autoResetButton, &listenButton, &eqOnButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    limitAttachment     = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "limit", limitButton);
    autoResetAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "autoreset", autoResetButton);
    listenAttachment    = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "listenref", listenButton);
    eqOnAttachment      = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "eqon", eqOnButton);

    matchButton.getProperties().set ("primary", true);
    matchButton.setColour (TextButton::textColourOffId, Colours::black);
    matchButton.onClick = [this] { match(); };
    resetButton.onClick = [this] { proc.requestReset(); };
    resetButton.setColour (TextButton::textColourOffId, ui::text);

    loadRefButton.setColour (TextButton::textColourOffId, ui::text);
    loadRefButton.onClick = [this] { chooseReference(); };
    clearRefButton.onClick = [this]
    {
        proc.clearReference();
        if (currentTarget (proc) == mc::kReferenceTarget) setParam ("target", 2.0f);
        setParam ("listenref", 0.0f);
    };
    learnButton.setColour (TextButton::textColourOffId, ui::text);
    learnButton.onClick = [this] { proc.learnMatchEq(); };

    for (auto* b : { &matchButton, &resetButton, &loadRefButton, &clearRefButton, &learnButton })
        addAndMakeVisible (b);

    scratch.resize (1024);
    while (proc.popHistory (scratch.data(), (int) scratch.size()) > 0) {}

   #ifdef SPARK_DEMO
    proc.runDemo (0);   // prepares and loads a demo reference
    setParam ("input", -1.5f);
    for (int i = 0; i < 80; ++i) proc.runDemo (4800 * 6);   // ~48 s of "song"
    setParam ("target", (float) mc::kReferenceTarget);
    proc.learnMatchEq();
    for (int i = 0; i < 60; ++i) proc.runDemo (4800);
   #endif

    timerCallback();
    startTimerHz (30);
    setSize (960, kCtlTop + kCtlH + 14);
}

MasterCheckEditor::~MasterCheckEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MasterCheckEditor::setupKnob (Knob& k, const char* id, const char* name)
{
    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 90, 18);
    k.slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    k.slider.setColour (Slider::textBoxTextColourId, ui::text);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
    k.label.setText (name, dontSendNotification);
    k.label.setJustificationType (Justification::centred);
    k.label.setFont (FontOptions (11.0f, Font::bold));
    addAndMakeVisible (k.label);
}

void MasterCheckEditor::setParam (const char* id, float plainValue)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
        prm->endChangeGesture();
    }
}

void MasterCheckEditor::chooseReference()
{
    chooser = std::make_unique<FileChooser> ("Choose a reference track", File(), "*.wav;*.wave;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f.existsAsFile())
        {
            proc.loadReference (f);
            selectReferenceWhenReady = true;
        }
    });
}

bool MasterCheckEditor::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (File (f).hasFileExtension ("wav;wave;aif;aiff;flac;mp3;ogg")) return true;
    return false;
}

void MasterCheckEditor::fileDragEnter (const StringArray&, int, int) { refInfo.dragHover = true; refInfo.repaint(); }
void MasterCheckEditor::fileDragExit (const StringArray&)            { refInfo.dragHover = false; refInfo.repaint(); }

void MasterCheckEditor::filesDropped (const StringArray& files, int, int)
{
    refInfo.dragHover = false;
    for (auto& f : files)
        if (File (f).hasFileExtension ("wav;wave;aif;aiff;flac;mp3;ogg"))
        {
            proc.loadReference (File (f));
            selectReferenceWhenReady = true;
            break;
        }
    refInfo.repaint();
}

void MasterCheckEditor::selectTarget (int index)
{
    if (index == mc::kReferenceTarget && proc.getReference() == nullptr)
    {
        chooseReference();
        return;
    }
    setParam ("target", (float) index);
    setParam ("ceiling", mc::truePeakLimitFor (index, proc.integrated.load(), proc.integratedValid.load()));
    timerCallback();
}

void MasterCheckEditor::match()
{
    const auto v = computeVerdict();
    if (! v.canMatch) return;
    const float current = proc.apvts.getRawParameterValue ("input")->load();
    setParam ("input", jlimit (-24.0f, 24.0f, current + v.matchDelta));
    const int t = currentTarget (proc);
    setParam ("ceiling", jmin (proc.apvts.getRawParameterValue ("ceiling")->load(),
                               mc::truePeakLimitFor (t, mc::getTarget (t).lufs, true)));
    if (t == mc::kReferenceTarget && proc.canLearnEq())
        proc.learnMatchEq();
    proc.requestReset();
}

Verdict MasterCheckEditor::computeVerdict() const
{
    Verdict v;
    const int t = currentTarget (proc);
    const auto target = mc::getTarget (t, proc.referenceLufs(), proc.referenceName());
    const bool isRef = t == mc::kReferenceTarget;
    const bool valid = proc.integratedValid.load();
    const float I = proc.integrated.load();
    const float tp = proc.truePeakMax.load();
    const float tpLimit = mc::truePeakLimitFor (t, I, valid);

    if (isRef && proc.getReference() == nullptr)
    {
        v.loudColour = ui::dim;
        v.loudText = "No reference loaded.";
        v.hint = "Drop a WAV / AIFF / FLAC / MP3 on the reference panel, or click LOAD REFERENCE.";
    }
    else if (! valid)
    {
        v.loudColour = ui::dim;
        v.loudText = "Play your song from start to finish to measure it.";
        v.hint = "Tip: put Master Check last on FL's Master mixer track.";
    }
    else if (target.upperLimitOnly)
    {
        const float aim = target.lufs - 0.5f;
        v.canMatch = I > target.lufs || I < target.lufs - 3.0f;
        v.matchDelta = aim - I;
        if (I <= target.lufs)
        {
            v.loudColour = ui::good;
            v.loudText = "PASS  -  at or below " + lufsText (target.lufs) + " LKFS";
            v.hint = I < target.lufs - 3.0f ? "Quieter than it needs to be. MATCH TARGET will bring it up to " + String (aim, 1) + "." : "Loudness is within the Atmos spec.";
        }
        else
        {
            v.loudColour = ui::bad;
            v.loudText = "FAIL  -  " + String (I - target.lufs, 1) + " LU too loud";
            v.hint = "Press MATCH TARGET (sets input " + signedFmt (v.matchDelta) + " dB), then play the song again.";
        }
    }
    else
    {
        const float d = I - target.lufs;
        const String where = isRef ? String ("the reference") : String (target.button).toLowerCase();
        v.canMatch = std::abs (d) > 0.3f || (isRef && proc.canLearnEq());
        v.matchDelta = std::abs (d) > 0.3f ? -d : 0.0f;
        if (std::abs (d) <= 1.0f)
        {
            v.loudColour = ui::good;
            v.loudText = "ON TARGET  (" + signedFmt (d) + " LU)";
            v.hint = isRef ? "Same loudness as the reference. Use the match EQ below for its tone."
                           : "Plays back at about the same level as other songs on " + where + ".";
        }
        else if (d > 0.0f)
        {
            v.loudColour = ui::warn;
            v.loudText = "LOUDER by " + String (d, 1) + " LU than " + (isRef ? String ("the reference") : String ("target"));
            v.hint = "MATCH TARGET sets input " + signedFmt (v.matchDelta) + " dB" + (isRef ? " and learns the match EQ" : String()) + ", then replay.";
        }
        else
        {
            v.loudColour = ui::warn;
            v.loudText = "QUIETER by " + String (-d, 1) + " LU than " + (isRef ? String ("the reference") : String ("target"));
            v.hint = "MATCH TARGET sets input " + signedFmt (v.matchDelta) + " dB" + (isRef ? " and learns the match EQ" : String()) + ", then replay.";
        }
    }

    if (tp < -100.0f)
    {
        v.peakColour = ui::dim;
        v.peakText = "True peak: waiting for audio";
    }
    else if (tp <= tpLimit + 0.05f)
    {
        v.peakColour = ui::good;
        v.peakText = "PASS  -  true peak at or below " + String (tpLimit, 1) + " dBTP";
    }
    else
    {
        v.peakColour = ui::bad;
        v.peakText = "FAIL  -  " + String (tp - tpLimit, 1) + " dB over " + String (tpLimit, 1) + " dBTP. Turn LIMITER on / lower CEILING.";
    }
    return v;
}

void MasterCheckEditor::timerCallback()
{
   #ifdef SPARK_DEMO
    proc.runDemo (1600);
   #endif

    const int n = proc.popHistory (scratch.data(), (int) scratch.size());
    if (n > 0) graph.addFrames (scratch.data(), n);

    const bool refReady = proc.getReference() != nullptr;
    if (selectReferenceWhenReady && proc.getRefStatus() != MasterCheckProcessor::RefStatus::Loading)
    {
        selectReferenceWhenReady = false;
        if (refReady) selectTarget (mc::kReferenceTarget);
    }

    const int t = currentTarget (proc);
    for (int i = 0; i < mc::kNumTargets; ++i)
        targetButtons[i].setToggleState (i == t, dontSendNotification);

    readout.verdict = computeVerdict();
    matchButton.setEnabled (readout.verdict.canMatch);
    listenButton.setEnabled (refReady);
    clearRefButton.setEnabled (refReady || proc.getRefStatus() == MasterCheckProcessor::RefStatus::Error);
    learnButton.setEnabled (proc.canLearnEq());
    learnButton.setTooltip (proc.canLearnEq() ? "Learn an EQ that moves your mix's tonal balance towards the reference"
                                              : "Load a reference and play at least 8 seconds of your song first");
    bars.update();

    for (auto* c : { (Component*) &readout, (Component*) &graph, (Component*) &bars, (Component*) &refInfo, (Component*) &spectrum })
        c->repaint();
    repaint (getLocalBounds().withTop (98).withHeight (24));
}

void MasterCheckEditor::paint (Graphics& g)
{
    g.fillAll (ui::bg);

    auto header = getLocalBounds().removeFromTop (56).reduced (22, 0);
    g.setColour (ui::text);
    g.setFont (FontOptions (21.0f, Font::bold));
    g.drawText ("SPARK MASTER CHECK", header, Justification::centredLeft);
    g.setColour (ui::accent);
    g.setFont (FontOptions (12.0f, Font::bold));
    g.drawText ("LOUDNESS + TRUE-PEAK + REFERENCE MATCH", header.withTrimmedLeft (232), Justification::centredLeft);
    g.setColour (ui::dim);
    g.setFont (FontOptions (11.5f));
    g.drawText ("ITU-R BS.1770-4  /  EBU R128", header, Justification::centredRight);

    const int t = currentTarget (proc);
    g.setColour (t == mc::kReferenceTarget ? ui::refCol : ui::dim);
    g.setFont (FontOptions (12.0f));
    g.drawText (mc::getTarget (t, proc.referenceLufs(), proc.referenceName()).spec,
                Rectangle<int> (22, 98, getWidth() - 44, 22), Justification::centredLeft);

    // match-EQ side panel and bottom controls backgrounds
    auto eqPanel = Rectangle<int> (getWidth() - 16 - 180, kRefTop, 180, kRefH).toFloat();
    g.setColour (ui::panel);
    g.fillRoundedRectangle (eqPanel, 10.0f);
    g.fillRoundedRectangle (Rectangle<int> (16, kCtlTop, getWidth() - 32, kCtlH).toFloat(), 12.0f);
}

void MasterCheckEditor::resized()
{
    auto targets = Rectangle<int> (18, 56, getWidth() - 36, 40);
    for (auto& b : targetButtons)
        b.setBounds (targets.removeFromLeft (150).reduced (2, 2));

    // meters row
    auto main = Rectangle<int> (16, kMainTop, getWidth() - 32, kMainH);
    readout.setBounds (main.removeFromLeft (300));
    main.removeFromLeft (10);
    bars.setBounds (main.removeFromRight (92));
    main.removeFromRight (10);
    graph.setBounds (main);

    // reference row
    auto refRow = Rectangle<int> (16, kRefTop, getWidth() - 32, kRefH);
    auto info = refRow.removeFromLeft (300);
    refInfo.setBounds (info);
    auto refButtons = info.reduced (10, 10).removeFromBottom (36);
    loadRefButton.setBounds (refButtons.removeFromLeft (112).reduced (0, 1));
    listenButton.setBounds (refButtons.removeFromLeft (102).reduced (0, 1));
    clearRefButton.setBounds (refButtons.reduced (0, 1));
    refRow.removeFromLeft (10);
    auto eqSide = refRow.removeFromRight (180);
    refRow.removeFromRight (10);
    spectrum.setBounds (refRow);

    auto eqArea = eqSide.reduced (10, 8);
    eqOnButton.setBounds (eqArea.removeFromTop (36));
    eqArea.removeFromTop (4);
    auto amountRow = eqArea.removeFromTop (66);
    eqAmount.label.setBounds (amountRow.removeFromLeft (58).withTrimmedTop (22).withHeight (20));
    eqAmount.slider.setBounds (amountRow);
    eqArea.removeFromTop (4);
    learnButton.setBounds (eqArea.removeFromTop (36));

    // bottom controls
    auto controls = Rectangle<int> (16, kCtlTop, getWidth() - 32, kCtlH).reduced (14, 10);
    for (auto& k : knobs)
    {
        auto cell = controls.removeFromLeft (130);
        k.label.setBounds (cell.removeFromTop (16));
        k.slider.setBounds (cell);
    }
    controls.removeFromLeft (20);
    auto toggles = controls.removeFromLeft (170);
    limitButton.setBounds (toggles.removeFromTop (toggles.getHeight() / 2).reduced (4, 10));
    autoResetButton.setBounds (toggles.reduced (4, 10));
    controls.removeFromLeft (10);
    matchButton.setBounds (controls.removeFromTop (controls.getHeight() / 2).reduced (4, 8));
    resetButton.setBounds (controls.reduced (4, 8));
}
