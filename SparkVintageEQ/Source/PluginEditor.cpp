#include "PluginEditor.h"

using namespace juce;

//==============================================================================
VintageLookAndFeel::VintageLookAndFeel (const vq::Theme& theme) : t (theme)
{
    setColour (Slider::textBoxTextColourId, t.text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, t.accent.withAlpha (0.3f));
    setColour (Label::textColourId, t.dim);
    setColour (TextButton::textColourOffId, t.dim);
    setColour (TextButton::textColourOnId, t.bg);
}

void VintageLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                           float pos, float startAngle, float endAngle, Slider& s)
{
    const bool isChoice = (bool) s.getProperties()["choice"];
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float full = jmin (b.getWidth(), b.getHeight()) * 0.5f - 4.0f;
    const float radius = isChoice ? full * 0.82f : full;
    const auto c = b.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);

    // Tick marks: one per step on switches, 11 on pots
    const int ticks = isChoice ? (int) (s.getMaximum() - s.getMinimum()) + 1 : 11;
    for (int i = 0; i < ticks; ++i)
    {
        const float a = startAngle + (endAngle - startAngle) * (float) i / (float) jmax (1, ticks - 1);
        const bool major = isChoice || i == 0 || i == ticks - 1 || i == ticks / 2;
        g.setColour (t.dim.withAlpha (major ? 0.9f : 0.5f));
        g.drawLine ({ c.getPointOnCircumference (radius + 1.0f, a), c.getPointOnCircumference (radius + (major ? 5.0f : 3.5f), a) },
                    major ? 1.6f : 1.1f);
    }

    const float r = radius - 4.0f;

    // Shadow
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c.translated (0.0f, 2.5f)));

    if (t.knobStyle == 0)   // skirted knob: coloured skirt, black cap, white line
    {
        g.setColour (t.knobCap);
        g.fillEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c), 1.0f);
        const float cr = r * 0.68f;
        g.setGradientFill (ColourGradient (t.knobBody.brighter (0.35f), c.x, c.y - cr, t.knobBody, c.x, c.y + cr, false));
        g.fillEllipse (Rectangle<float> (cr * 2.0f, cr * 2.0f).withCentre (c));
        g.setColour (t.pointer);
        g.drawLine ({ c.getPointOnCircumference (cr * 0.15f, angle), c.getPointOnCircumference (r * 0.97f, angle) }, 2.4f);
    }
    else if (t.knobStyle == 1)   // console knob: grey body, lighter cap, red pointer
    {
        g.setGradientFill (ColourGradient (t.knobBody.brighter (0.3f), c.x, c.y - r, t.knobBody.darker (0.3f), c.x, c.y + r, false));
        g.fillEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
        g.setColour (Colours::black.withAlpha (0.4f));
        g.drawEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c), 1.0f);
        const float cr = r * 0.55f;
        g.setGradientFill (ColourGradient (t.knobCap.brighter (0.2f), c.x, c.y - cr, t.knobCap.darker (0.25f), c.x, c.y + cr, false));
        g.fillEllipse (Rectangle<float> (cr * 2.0f, cr * 2.0f).withCentre (c));
        g.setColour (t.pointer);
        g.drawLine ({ c.getPointOnCircumference (r * 0.25f, angle), c.getPointOnCircumference (r * 0.95f, angle) }, 3.0f);
    }
    else   // chicken-head: small round base with a long tapered pointer
    {
        const float br = r * 0.5f;
        g.setColour (t.knobBody.brighter (0.1f));
        g.fillEllipse (Rectangle<float> (br * 2.0f, br * 2.0f).withCentre (c));

        // Long narrow nose towards the value, short rounded tail behind
        Path head;
        head.startNewSubPath (0.0f, -r);
        head.lineTo (r * 0.2f, -r * 0.45f);
        head.lineTo (r * 0.36f, r * 0.12f);
        head.quadraticTo (0.0f, r * 0.48f, -r * 0.36f, r * 0.12f);
        head.lineTo (-r * 0.2f, -r * 0.45f);
        head.closeSubPath();
        head.applyTransform (AffineTransform::rotation (angle).translated (c));
        g.setGradientFill (ColourGradient (t.knobBody.brighter (0.25f), c.x, c.y - r, t.knobBody, c.x, c.y + r, false));
        g.fillPath (head);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.strokePath (head, PathStrokeType (1.0f));
        g.setColour (t.pointer);
        g.drawLine ({ c.getPointOnCircumference (r * 0.1f, angle), c.getPointOnCircumference (r * 0.88f, angle) }, 2.0f);
    }
}

void VintageLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (3.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? t.accent : t.bg.brighter (highlighted ? 0.12f : 0.04f));
    if (down) g.setColour (t.accent.darker (0.3f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colours::white.withAlpha (on ? 0.0f : 0.1f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

//==============================================================================
ResponseCurve::ResponseCurve (VintageEqProcessor& p) : proc (p)
{
    model = proc.info.create();
    model->setSampleRate (192000.0);   // high rate so the drawn curve doesn't cramp near 20k
    values.resize (proc.info.params.size());
    timerCallback();
    startTimerHz (30);
}

void ResponseCurve::timerCallback()
{
    for (size_t i = 0; i < values.size(); ++i)
        values[i] = proc.apvts.getRawParameterValue (proc.info.params[i].id)->load();
    if (values != last)
    {
        last = values;
        model->compute (values.data());
        repaint();
    }
}

void ResponseCurve::paint (Graphics& g)
{
    const auto& t = proc.info.theme;
    auto area = getLocalBounds().toFloat();
    g.setColour (t.bg.darker (0.45f));
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (area, 10.0f, 1.0f);

    auto plot = area.reduced (14.0f, 12.0f);
    constexpr float range = 20.0f;
    const float lmin = std::log10 (20.0f), lmax = std::log10 (20000.0f);
    auto xFor = [&] (float f) { return plot.getX() + (std::log10 (f) - lmin) / (lmax - lmin) * plot.getWidth(); };
    auto yFor = [&] (float db) { return plot.getCentreY() - jlimit (-range, range, db) / range * plot.getHeight() * 0.5f; };

    g.setFont (FontOptions (10.0f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xFor (f);
        g.setColour (Colours::white.withAlpha (0.05f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (t.dim.withAlpha (0.8f));
        g.drawText (f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f),
                    Rectangle<float> (x - 20.0f, plot.getBottom() - 13.0f, 40.0f, 12.0f), Justification::centred);
    }
    for (float db : { -18.0f, -12.0f, -6.0f, 0.0f, 6.0f, 12.0f, 18.0f })
    {
        const float y = yFor (db);
        g.setColour (Colours::white.withAlpha (db > -0.5f && db < 0.5f ? 0.14f : 0.05f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        if (db > -0.5f && db < 0.5f) continue;
        g.setColour (t.dim.withAlpha (0.7f));
        g.drawText ((db > 0 ? "+" : "") + String ((int) db), Rectangle<float> (plot.getX() + 2.0f, y - 6.0f, 30.0f, 12.0f), Justification::left);
    }

    Path line, fill;
    const int steps = (int) plot.getWidth();
    for (int i = 0; i <= steps; ++i)
    {
        const float x = plot.getX() + (float) i;
        const float f = std::pow (10.0f, lmin + (lmax - lmin) * (float) i / (float) steps);
        const float y = yFor ((float) model->magnitudeDb (f));
        if (i == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, yFor (0.0f)); }
        else line.lineTo (x, y);
        fill.lineTo (x, y);
    }
    fill.lineTo (plot.getRight(), yFor (0.0f));
    fill.closeSubPath();

    g.setColour (t.curve.withAlpha (0.18f));
    g.fillPath (fill);
    g.setColour (t.curve);
    g.strokePath (line, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
}

//==============================================================================
VintageEqEditor::VintageEqEditor (VintageEqProcessor& p)
    : AudioProcessorEditor (&p), proc (p), lnf (p.info.theme), curve (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (curve);

    for (auto& spec : proc.info.params)
        addControl (spec.id, spec.section, spec.label,
                    spec.kind == vq::ParamSpec::Toggle, spec.kind == vq::ParamSpec::Choice);
    addControl ("drive", "OUTPUT", "DRIVE", false, false);
    addControl ("output", "OUTPUT", "LEVEL", false, false);

   #ifdef SPARK_DEMO   // screenshot builds only: dial in a typical setting
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };
    if (SPARK_EQ_MODEL == 0) { set ("lf_gain", 4.0f); set ("lf_freq", 3); set ("mf_gain", -3.0f); set ("mf_freq", 2); set ("hf_gain", 6.0f); set ("hf_freq", 3); set ("hf_peak", 1); }
    if (SPARK_EQ_MODEL == 1) { set ("hpf", 1); set ("lf_gain", 6.0f); set ("lf_freq", 1); set ("mf_gain", 4.0f); set ("mf_freq", 3); set ("hf_gain", 5.0f); }
    if (SPARK_EQ_MODEL == 2) { set ("lf_freq", 2); set ("lf_boost", 6.0f); set ("lf_atten", 4.0f); set ("hf_freq", 4); set ("hf_boost", 4.0f); set ("hf_bw", 6.0f); set ("hfa_freq", 2); set ("hf_atten", 3.0f); }
   #endif

    int maxH = 0;
    for (auto& s : sections) maxH = jmax (maxH, columnHeight (s));

    const int numCols = sections.size();
    const int width  = jmax (560, kMargin * 2 + numCols * kColW + (numCols - 1) * kGap);
    const int height = kHeader + kCurve + 14 + maxH + kMargin;
    setSize (width, height);
}

VintageEqEditor::~VintageEqEditor()
{
    setLookAndFeel (nullptr);
}

void VintageEqEditor::addControl (const String& id, const String& section, const String& label,
                                  bool isToggle, bool isChoice)
{
    auto c = std::make_unique<Control>();
    c->section = section;
    c->label = label;
    c->isToggle = isToggle;
    c->isChoice = isChoice;
    sections.addIfNotAlreadyThere (section);

    if (isToggle)
    {
        c->button.setButtonText (label);
        c->button.setClickingTogglesState (true);
        addAndMakeVisible (c->button);
        c->buttonAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, c->button);
    }
    else
    {
        c->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        c->slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 16);
        c->slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        c->slider.setColour (Slider::textBoxTextColourId, proc.info.theme.text);
        c->slider.getProperties().set ("choice", isChoice);
        c->slider.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        addAndMakeVisible (c->slider);
        c->sliderAttachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, c->slider);

        c->caption.setText (label, dontSendNotification);
        c->caption.setJustificationType (Justification::centred);
        c->caption.setFont (FontOptions (10.5f, Font::bold));
        addAndMakeVisible (c->caption);
    }
    controls.push_back (std::move (c));
}

int VintageEqEditor::columnHeight (const String& section) const
{
    int h = kSectionLabelH + 8;
    for (auto& c : controls)
        if (c->section == section)
            h += c->isToggle ? kToggleH : kKnobH;
    return h;
}

void VintageEqEditor::paint (Graphics& g)
{
    const auto& t = proc.info.theme;
    g.fillAll (t.bg);

    // Subtle brushed-panel texture
    Random rng (42);
    for (int y = 0; y < getHeight(); y += 2)
    {
        g.setColour (Colours::white.withAlpha (0.008f + rng.nextFloat() * 0.012f));
        g.drawHorizontalLine (y, 0.0f, (float) getWidth());
    }

    // Screws
    for (auto pt : { Point<float> (12, 12), Point<float> ((float) getWidth() - 12, 12),
                     Point<float> (12, (float) getHeight() - 12), Point<float> ((float) getWidth() - 12, (float) getHeight() - 12) })
    {
        g.setColour (Colours::black.withAlpha (0.4f));
        g.fillEllipse (Rectangle<float> (9, 9).withCentre (pt.translated (0, 1)));
        g.setColour (t.dim.withAlpha (0.8f));
        g.fillEllipse (Rectangle<float> (8, 8).withCentre (pt));
        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawLine (pt.x - 3, pt.y + 1.5f, pt.x + 3, pt.y - 1.5f, 1.0f);
    }

    auto header = getLocalBounds().removeFromTop (kHeader).reduced (kMargin + 8, 0);
    g.setColour (t.text);
    g.setFont (FontOptions (22.0f, Font::bold));
    g.drawText (proc.info.name, header, Justification::centredLeft);
    g.setColour (t.accent);
    g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("SPARK VINTAGE SERIES", header.withTrimmedBottom (34), Justification::bottomRight);
    g.setColour (t.dim);
    g.setFont (FontOptions (11.5f));
    g.drawText (proc.info.tagline, header.withTrimmedTop (30), Justification::centredRight);

    // Column panels + section names
    int x = kMargin;
    const int top = kHeader + kCurve + 14;
    for (auto& s : sections)
    {
        auto col = Rectangle<int> (x, top, kColW, columnHeight (s)).toFloat();
        g.setColour (s == "OUTPUT" ? t.panel.darker (0.15f) : t.panel);
        g.fillRoundedRectangle (col, 10.0f);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (col, 10.0f, 1.0f);
        g.setColour (s == "OUTPUT" ? t.accent : t.text);
        g.setFont (FontOptions (12.0f, Font::bold));
        g.drawText (s, col.removeFromTop ((float) kSectionLabelH), Justification::centred);
        x += kColW + kGap;
    }
}

void VintageEqEditor::resized()
{
    curve.setBounds (kMargin, kHeader, getWidth() - kMargin * 2, kCurve);

    int x = kMargin;
    const int top = kHeader + kCurve + 14;
    for (auto& s : sections)
    {
        int y = top + kSectionLabelH;
        for (auto& c : controls)
        {
            if (c->section != s) continue;
            if (c->isToggle)
            {
                c->button.setBounds (x + 14, y + 4, kColW - 28, kToggleH - 10);
                y += kToggleH;
            }
            else
            {
                auto cell = Rectangle<int> (x, y, kColW, kKnobH);
                c->caption.setBounds (cell.removeFromTop (14));
                c->slider.setBounds (cell.reduced (8, 0));
                y += kKnobH;
            }
        }
        x += kColW + kGap;
    }
}
