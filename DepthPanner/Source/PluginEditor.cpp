#include "PluginEditor.h"

using namespace juce;

//==============================================================================
DepthLookAndFeel::DepthLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, ui::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, ui::accent.withAlpha (0.3f));
    setColour (Label::textColourId, ui::dim);
}

void DepthLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                         float pos, float startAngle, float endAngle, Slider&)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float radius = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float lw = 4.0f;
    const float arcR = radius - lw;

    Path trackPath;
    trackPath.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (ui::track);
    g.strokePath (trackPath, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    Path valuePath;
    valuePath.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
    g.setColour (ui::accent);
    g.strokePath (valuePath, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    const float kr = radius - lw * 2.6f;
    g.setColour (Colour (0xff1e2733));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

    const auto p1 = c.getPointOnCircumference (kr * 0.30f, angle);
    const auto p2 = c.getPointOnCircumference (kr * 0.85f, angle);
    g.setColour (ui::text);
    g.drawLine ({ p1, p2 }, 2.0f);
}

//==============================================================================
DepthPad::DepthPad (AudioProcessorValueTreeState& state)
{
    panParam   = state.getParameter ("pan");
    depthParam = state.getParameter ("depth");
    setMouseCursor (MouseCursor::CrosshairCursor);
    startTimerHz (30);
}

DepthPad::~DepthPad() { stopTimer(); }

Rectangle<float> DepthPad::padArea() const
{
    return getLocalBounds().toFloat().reduced (16.0f);
}

void DepthPad::timerCallback()
{
    const float p = panParam->getValue(), d = depthParam->getValue();
    if (std::abs (p - lastPan) > 1.0e-6f || std::abs (d - lastDepth) > 1.0e-6f)
    {
        lastPan = p; lastDepth = d;
        repaint();
    }
}

void DepthPad::setFromMouse (Point<float> pt)
{
    const auto r = padArea().reduced (28.0f);
    const float nx = jlimit (0.0f, 1.0f, (pt.x - r.getX()) / r.getWidth());
    const float ny = jlimit (0.0f, 1.0f, (pt.y - r.getY()) / r.getHeight());
    panParam->setValueNotifyingHost (nx);
    depthParam->setValueNotifyingHost (ny);
}

void DepthPad::mouseDown (const MouseEvent& e)
{
    dragging = true;
    panParam->beginChangeGesture();
    depthParam->beginChangeGesture();
    setFromMouse (e.position);
}

void DepthPad::mouseDrag (const MouseEvent& e) { if (dragging) setFromMouse (e.position); }

void DepthPad::mouseUp (const MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    panParam->endChangeGesture();
    depthParam->endChangeGesture();
}

void DepthPad::mouseDoubleClick (const MouseEvent&)
{
    // Reset to front-centre
    panParam->beginChangeGesture();   panParam->setValueNotifyingHost (panParam->getDefaultValue());   panParam->endChangeGesture();
    depthParam->beginChangeGesture(); depthParam->setValueNotifyingHost (depthParam->getDefaultValue()); depthParam->endChangeGesture();
}

void DepthPad::paint (Graphics& g)
{
    const auto r = padArea();

    // Background: warmer at the front, cooler/darker behind
    ColourGradient grad (Colour (0xff1c2a36), r.getCentreX(), r.getY(),
                         Colour (0xff10151d), r.getCentreX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r, 12.0f, 1.0f);

    // Grid
    g.setColour (Colours::white.withAlpha (0.045f));
    for (int i = 1; i < 4; ++i)
    {
        const float fx = r.getX() + r.getWidth() * (float) i / 4.0f;
        const float fy = r.getY() + r.getHeight() * (float) i / 4.0f;
        g.drawLine (fx, r.getY() + 6, fx, r.getBottom() - 6, 1.0f);
        g.drawLine (r.getX() + 6, fy, r.getRight() - 6, fy, 1.0f);
    }

    // Listener (top-down head, facing front/up)
    const auto c = r.getCentre();
    for (float rad : { 45.0f, 90.0f, 135.0f })
    {
        g.setColour (Colours::white.withAlpha (0.035f));
        g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 1.0f);
    }
    const float hr = 15.0f;
    g.setColour (Colour (0xff2c3746));
    g.fillEllipse (c.x - hr - 4, c.y - 5, 7, 10);           // left ear
    g.fillEllipse (c.x + hr - 3, c.y - 5, 7, 10);           // right ear
    Path nose;
    nose.addTriangle (c.x - 5, c.y - hr + 2, c.x + 5, c.y - hr + 2, c.x, c.y - hr - 8);
    g.fillPath (nose);
    g.setColour (Colour (0xff3a4758));
    g.fillEllipse (c.x - hr, c.y - hr, hr * 2, hr * 2);

    // Labels
    g.setFont (FontOptions (12.0f, Font::bold));
    g.setColour (ui::dim);
    g.drawText ("FRONT", r.withHeight (24.0f), Justification::centred);
    g.drawText ("BACK", r.withTrimmedTop (r.getHeight() - 24.0f), Justification::centred);
    g.drawText ("L", r.withWidth (22.0f), Justification::centred);
    g.drawText ("R", r.withTrimmedLeft (r.getWidth() - 22.0f), Justification::centred);

    // Source position
    const float pan01 = panParam->getValue();
    const float depth = depthParam->getValue();
    const auto inner = r.reduced (28.0f);
    const Point<float> pos (inner.getX() + pan01 * inner.getWidth(), inner.getY() + depth * inner.getHeight());
    const auto col = ui::accent.interpolatedWith (ui::accentBack, depth);
    const float size = jmap (depth, 24.0f, 12.0f);

    g.setColour (col.withAlpha (0.25f));
    g.drawLine ({ c, pos }, 1.0f);
    g.setColour (col.withAlpha (0.18f));
    g.fillEllipse (Rectangle<float> (size * 2.4f, size * 2.4f).withCentre (pos));
    g.setColour (col);
    g.fillEllipse (Rectangle<float> (size, size).withCentre (pos));
    g.setColour (Colours::white.withAlpha (0.8f));
    g.drawEllipse (Rectangle<float> (size, size).withCentre (pos), 1.5f);

    // Readout
    g.setFont (FontOptions (12.0f));
    g.setColour (ui::text.withAlpha (0.8f));
    const String txt = "Pan " + panParam->getCurrentValueAsText() + "   |   " + depthParam->getCurrentValueAsText();
    g.drawText (txt, r.reduced (12.0f, 6.0f).removeFromTop (18.0f), Justification::centredLeft);
}

//==============================================================================
DepthPannerEditor::DepthPannerEditor (DepthPannerProcessor& p)
    : AudioProcessorEditor (&p), proc (p), pad (p.apvts)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (pad);

    const char* ids[]    = { "intensity", "room", "narrow", "mix", "output" };
    const char* names[]  = { "INTENSITY", "ROOM", "NARROW", "MIX", "OUTPUT" };

    for (int i = 0; i < 5; ++i)
    {
        auto& k = knobs[i];
        k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 72, 18);
        k.slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        k.slider.setColour (Slider::textBoxTextColourId, ui::text);
        addAndMakeVisible (k.slider);
        k.attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, ids[i], k.slider);

        k.label.setText (names[i], dontSendNotification);
        k.label.setJustificationType (Justification::centred);
        k.label.setFont (FontOptions (11.0f, Font::bold));
        addAndMakeVisible (k.label);
    }

    setSize (500, 560);
}

DepthPannerEditor::~DepthPannerEditor()
{
    setLookAndFeel (nullptr);
}

void DepthPannerEditor::paint (Graphics& g)
{
    g.fillAll (ui::bg);

    auto header = getLocalBounds().removeFromTop (52).reduced (20, 0);
    g.setColour (ui::text);
    g.setFont (FontOptions (20.0f, Font::bold));
    g.drawText ("DEPTH PANNER", header, Justification::centredLeft);
    g.setColour (ui::dim);
    g.setFont (FontOptions (12.0f));
    g.drawText ("drag to place  /  double-click to reset", header, Justification::centredRight);

    auto knobArea = getLocalBounds().removeFromBottom (150).reduced (14, 10).toFloat();
    g.setColour (ui::panel);
    g.fillRoundedRectangle (knobArea, 12.0f);
}

void DepthPannerEditor::resized()
{
    auto b = getLocalBounds();
    b.removeFromTop (44);
    auto knobArea = b.removeFromBottom (150).reduced (14, 10);
    pad.setBounds (b.reduced (4, 0));

    knobArea.reduce (6, 8);
    const int w = knobArea.getWidth() / 5;
    for (auto& k : knobs)
    {
        auto cell = knobArea.removeFromLeft (w);
        k.label.setBounds (cell.removeFromTop (18));
        k.slider.setBounds (cell);
    }
}
