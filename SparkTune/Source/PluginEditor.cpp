#include "PluginEditor.h"

using namespace juce;

namespace
{
const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

String noteName (int midi)
{
    if (midi < 0) return "--";
    return String (noteNames[midi % 12]) + String (midi / 12 - 1);
}

constexpr int kW = 960, kH = 650;
constexpr float kSeconds = 5.0f;     // visible history
constexpr float kRange = 8.0f;       // semitones above/below the centre
}

//==============================================================================
TuneLookAndFeel::TuneLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, ui::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, ui::accent.withAlpha (0.3f));
    setColour (Label::textColourId, ui::dim);
    setColour (TextButton::textColourOffId, ui::dim);
    setColour (TextButton::textColourOnId, Colours::black);
    setColour (ComboBox::textColourId, ui::text);
    setColour (ComboBox::arrowColourId, ui::accent);
    setColour (PopupMenu::backgroundColourId, ui::panel);
    setColour (PopupMenu::textColourId, ui::text);
    setColour (PopupMenu::highlightedBackgroundColourId, ui::accent.withAlpha (0.25f));
    setColour (PopupMenu::highlightedTextColourId, ui::text);
}

void TuneLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                        float pos, float startAngle, float endAngle, Slider& s)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float radius = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float lw = 4.0f, arcR = radius - lw;
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float zero = bipolar ? startAngle + (float) s.valueToProportionOfLength (0.0) * (endAngle - startAngle) : startAngle;
    const Colour col = (bool) s.getProperties()["harmony"] ? ui::harm1 : ui::accent;

    Path tr; tr.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (ui::track);
    g.strokePath (tr, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    Path va; va.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, jmin (zero, angle), jmax (zero, angle), true);
    g.setColour (col);
    g.strokePath (va, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    const float kr = radius - lw * 2.6f;
    g.setGradientFill (ColourGradient (Colour (0xff2f333d), c.x, c.y - kr, Colour (0xff181a20), c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);
    g.setColour (ui::text);
    g.drawLine ({ c.getPointOnCircumference (kr * 0.3f, angle), c.getPointOnCircumference (kr * 0.85f, angle) }, 2.0f);
}

void TuneLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? ui::accent : ui::panel.brighter (highlighted ? 0.18f : 0.08f));
    if (down) g.setColour (ui::accent.darker (0.3f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colours::white.withAlpha (on ? 0.0f : 0.09f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

void TuneLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
    g.setColour (ui::panel.brighter (box.isMouseOver (true) ? 0.16f : 0.08f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colours::white.withAlpha (0.09f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 5.0f, ay - 2.5f, ax + 5.0f, ay - 2.5f, ax, ay + 3.5f);
    g.setColour (ui::accent);
    g.fillPath (arrow);
}

Font TuneLookAndFeel::getComboBoxFont (ComboBox&) { return Font (FontOptions (15.0f, Font::bold)); }

void TuneLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

//==============================================================================
PitchGraph::PitchGraph (SparkTuneProcessor& p) : proc (p)
{
    history.assign (kHistory, {});
    scratch.resize (1024);
    while (proc.popFrames (scratch.data(), (int) scratch.size()) > 0) {}
    startTimerHz (60);
}

PitchGraph::~PitchGraph() { stopTimer(); }

void PitchGraph::timerCallback()
{
    int n;
    const float fps = jmax (1.0f, proc.framesPerSecond());
    while ((n = proc.popFrames (scratch.data(), (int) scratch.size())) > 0)
        for (int i = 0; i < n; ++i)
        {
            history[(size_t) writeIdx] = scratch[(size_t) i];
            writeIdx = (writeIdx + 1) % kHistory;
            if (scratch[(size_t) i].inMidi > 0.0f) { latest = scratch[(size_t) i]; latestAge = 0.0f; }
            else latestAge += 1.0f / fps;
        }

    // follow the singer: centre on the recent average pitch
    const int visible = jmin (kHistory, (int) (fps * 2.0f));
    float sum = 0.0f; int count = 0;
    for (int i = 0; i < visible; ++i)
    {
        const auto& f = history[(size_t) ((writeIdx - 1 - i + kHistory) % kHistory)];
        if (f.outMidi > 0.0f) { sum += f.outMidi; ++count; }
    }
    if (count > 10)
    {
        const float target = sum / (float) count;
        if (std::abs (target - centre) > 1.5f) centre += (target - centre) * 0.08f;
    }
    repaint();
}

void PitchGraph::paint (Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (ui::plot);
    g.fillRoundedRectangle (area, 10.0f);

    auto plot = area.reduced (10.0f, 8.0f);
    plot.removeFromLeft (34.0f);   // note names
    const float lo = std::round (centre) - kRange - 0.5f, hi = std::round (centre) + kRange + 0.5f;
    auto yFor = [&] (float m) { return plot.getBottom() - (m - lo) / (hi - lo) * plot.getHeight(); };

    // Piano-roll rows: notes in the active key/scale lighter, root brightest
    const int key = (int) proc.apvts.getRawParameterValue ("key")->load();
    const int scale = (int) proc.apvts.getRawParameterValue ("scale")->load();
    const bool midiOn = proc.apvts.getRawParameterValue ("midi")->load() > 0.5f;
    const int held = proc.heldMask.load();
    const uint16_t mask = (midiOn && held != 0) ? (uint16_t) held : tune::scaleMask (key, scale);

    g.setFont (FontOptions (10.5f));
    for (int n = (int) std::ceil (lo); n <= (int) std::floor (hi); ++n)
    {
        const float y0 = yFor ((float) n + 0.5f), y1 = yFor ((float) n - 0.5f);
        auto row = Rectangle<float> (plot.getX(), y0, plot.getWidth(), y1 - y0);
        const bool inScale = tune::allowed (mask, n);
        const bool isRoot = ! (midiOn && held != 0) && (n % 12) == key;
        if (inScale)
        {
            g.setColour (Colours::white.withAlpha (isRoot ? 0.075f : 0.04f));
            g.fillRect (row.reduced (0.0f, 0.5f));
        }
        g.setColour (Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine ((int) y0, plot.getX(), plot.getRight());
        g.setColour (inScale ? (isRoot ? ui::accent : ui::text.withAlpha (0.75f)) : ui::dim.withAlpha (0.45f));
        g.drawText (noteName (n), Rectangle<float> (area.getX() + 6.0f, row.getCentreY() - 7.0f, 36.0f, 14.0f), Justification::left);
    }

    // second markers
    for (int s = 1; s < (int) kSeconds; ++s)
    {
        const float x = plot.getRight() - plot.getWidth() * (float) s / kSeconds;
        g.setColour (Colours::white.withAlpha (0.04f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
    }

    const float fps = jmax (1.0f, proc.framesPerSecond());
    const int visible = jmin (kHistory - 1, (int) (fps * kSeconds));

    auto drawLine = [&] (auto getter, Colour c, float thickness)
    {
        Path path;
        bool drawing = false;
        float prev = -1.0f;
        for (int i = visible; i >= 0; --i)
        {
            const auto& f = history[(size_t) ((writeIdx - 1 - i + kHistory) % kHistory)];
            const float m = getter (f);
            const float x = plot.getRight() - plot.getWidth() * (float) i / (float) visible;
            if (m <= 0.0f || (drawing && std::abs (m - prev) > 2.5f))
            {
                drawing = false;
                if (m <= 0.0f) { prev = -1.0f; continue; }
            }
            const float y = yFor (m);   // off-range parts are clipped away
            if (! drawing) { path.startNewSubPath (x, y); drawing = true; }
            else path.lineTo (x, y);
            prev = m;
        }
        g.setColour (c);
        g.strokePath (path, PathStrokeType (thickness, PathStrokeType::curved, PathStrokeType::rounded));
    };

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());
    drawLine ([] (const tune::VocalTuner::Frame& f) { return f.h2; }, ui::harm2.withAlpha (0.7f), 1.6f);
    drawLine ([] (const tune::VocalTuner::Frame& f) { return f.h1; }, ui::harm1.withAlpha (0.75f), 1.6f);
    drawLine ([] (const tune::VocalTuner::Frame& f) { return f.inMidi; }, ui::input.withAlpha (0.85f), 1.5f);
    drawLine ([] (const tune::VocalTuner::Frame& f) { return f.outMidi; }, ui::accent, 2.4f);
    g.restoreState();

    // legend
    auto lg = Rectangle<float> (plot.getRight() - 300.0f, plot.getY() + 4.0f, 296.0f, 14.0f);
    g.setColour (ui::plot.withAlpha (0.85f));
    g.fillRoundedRectangle (lg.expanded (6.0f, 4.0f), 6.0f);
    g.setFont (FontOptions (11.0f, Font::bold));
    auto item = [&] (const char* t, Colour c, float w)
    {
        auto r = lg.removeFromLeft (w);
        g.setColour (c);
        g.fillRoundedRectangle (r.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 3.0f), 1.5f);
        g.setColour (c.withAlpha (0.9f));
        g.drawText (t, r.withTrimmedLeft (5.0f), Justification::left);
    };
    item ("INPUT", ui::input, 66.0f);
    item ("TUNED", ui::accent, 70.0f);
    item ("HARM 1", ui::harm1, 78.0f);
    item ("HARM 2", ui::harm2, 78.0f);

    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (area, 10.0f, 1.0f);
}

//==============================================================================
SparkTuneEditor::SparkTuneEditor (SparkTuneProcessor& p)
    : AudioProcessorEditor (&p), proc (p), graph (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (graph);

    setupCombo (key, "key", "KEY");
    setupCombo (scale, "scale", "SCALE");
    setupCombo (harm1, "harm1", "VOICE 1");
    setupCombo (harm2, "harm2", "VOICE 2");

    setupKnob (retune, "retune", "RETUNE SPEED");
    setupKnob (humanize, "humanize", "HUMANIZE");
    setupKnob (vibrato, "vibrato", "NATURAL VIBRATO");
    setupKnob (formant, "formant", "FORMANT");
    setupKnob (transpose, "transpose", "TRANSPOSE");
    setupKnob (mix, "mix", "MIX");
    setupKnob (harmLevel, "harmlevel", "LEVEL");
    setupKnob (harmWidth, "harmwidth", "WIDTH");
    harmLevel.slider.getProperties().set ("harmony", true);
    harmWidth.slider.getProperties().set ("harmony", true);

    for (auto* b : { &learnButton, &midiButton, &useButton })
    {
        b->setColour (TextButton::textColourOnId, Colours::black);
        addAndMakeVisible (*b);
    }
    learnButton.setClickingTogglesState (true);
    midiButton.setClickingTogglesState (true);
    learnAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "learn", learnButton);
    midiAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "midi", midiButton);
    useButton.onClick = [this] { applyDetectedKey(); };
    learnButton.setTooltip ("Sing or play the vocal: Spark Tune listens and works out the key");
    midiButton.setTooltip ("Held MIDI notes become the target notes (route a MIDI Out channel to this plugin)");

    for (auto* l : { &detectLabel, &midiLabel })
    {
        l->setFont (FontOptions (13.0f));
        l->setColour (Label::textColourId, ui::dim);
        addAndMakeVisible (*l);
    }

   #ifdef SPARK_DEMO
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };
    set ("key", 9); set ("scale", 2); set ("retune", 12.0f); set ("humanize", 0.3f); set ("harm1", 1); set ("harm2", 3);
   #endif

    setSize (kW, kH);
    startTimerHz (20);
}

SparkTuneEditor::~SparkTuneEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SparkTuneEditor::setupKnob (Knob& k, const char* id, const char* name)
{
    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 86, 20);
    k.slider.setColour (Slider::textBoxTextColourId, ui::text);
    k.slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    addAndMakeVisible (k.slider);
    k.label.setText (name, dontSendNotification);
    k.label.setJustificationType (Justification::centred);
    k.label.setFont (FontOptions (12.0f, Font::bold));
    k.label.setColour (Label::textColourId, ui::dim);
    addAndMakeVisible (k.label);
    k.attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
}

void SparkTuneEditor::setupCombo (Combo& c, const char* id, const char* name)
{
    if (auto* prm = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (id)))
        c.box.addItemList (prm->choices, 1);
    addAndMakeVisible (c.box);
    c.label.setText (name, dontSendNotification);
    c.label.setFont (FontOptions (12.0f, Font::bold));
    c.label.setColour (Label::textColourId, ui::dim);
    addAndMakeVisible (c.label);
    c.attachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, c.box);
}

void SparkTuneEditor::applyDetectedKey()
{
    const int k = proc.detectedKey.load();
    if (k < 0) return;
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = proc.apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    };
    set ("key", (float) k);
    set ("scale", (float) proc.detectedScale.load());
    set ("learn", 0.0f);
}

void SparkTuneEditor::timerCallback()
{
    // key detection status
    const bool learning = learnButton.getToggleState();
    const int k = proc.detectedKey.load();
    String status;
    if (learning)
        status = k < 0 ? String ("Listening... sing or play the vocal")
                       : "Hearing " + String (noteNames[k]) + " " + tune::scaleName (proc.detectedScale.load())
                             + "  (" + String (roundToInt (proc.detectedConfidence.load() * 100.0f)) + "% sure)";
    else if (k >= 0)
        status = "Last detected: " + String (noteNames[k]) + " " + tune::scaleName (proc.detectedScale.load());
    else
        status = "Press DETECT KEY and play the vocal";
    detectLabel.setText (status, dontSendNotification);
    detectLabel.setColour (Label::textColourId, learning && k >= 0 ? ui::good : ui::dim);
    useButton.setEnabled (k >= 0);
    useButton.setAlpha (k >= 0 ? 1.0f : 0.4f);

    // MIDI status
    const bool midiOn = midiButton.getToggleState();
    const int held = proc.heldMask.load();
    String m;
    if (midiOn)
    {
        if (held == 0) m = "Waiting for notes (using key/scale)";
        else
        {
            m = "Targets:";
            for (int i = 0; i < 12; ++i)
                if (held & (1 << i)) m << " " << noteNames[i];
        }
    }
    midiLabel.setText (m, dontSendNotification);
    midiLabel.setColour (Label::textColourId, held != 0 ? ui::good : ui::dim);

    repaint (readoutArea);
}

void SparkTuneEditor::paint (Graphics& g)
{
    g.fillAll (ui::bg);

    // header
    g.setColour (ui::text);
    g.setFont (FontOptions (28.0f, Font::bold));
    g.drawText ("SPARK TUNE", 24, 16, 300, 34, Justification::left);
    g.setColour (ui::dim);
    g.setFont (FontOptions (13.0f));
    g.drawText ("real-time vocal pitch correction  /  harmonies  /  key detection", 24, 48, 520, 18, Justification::left);

    // live note readout
    auto r = readoutArea.toFloat();
    g.setColour (ui::panel);
    g.fillRoundedRectangle (r, 8.0f);
    const auto& f = graph.latest;
    const bool active = graph.latestAge < 0.4f && f.target >= 0;
    g.setColour (active ? ui::accent : ui::dim.withAlpha (0.5f));
    g.setFont (FontOptions (30.0f, Font::bold));
    g.drawText (active ? noteName (f.target) : String ("--"), r.withWidth (92.0f), Justification::centred);

    // tuning meter: input cents relative to the target note
    auto meter = r.withTrimmedLeft (96.0f).reduced (10.0f, 14.0f);
    auto bar = meter.removeFromTop (12.0f);
    g.setColour (ui::track);
    g.fillRoundedRectangle (bar, 4.0f);
    g.setColour (ui::dim.withAlpha (0.6f));
    g.fillRect (bar.getCentreX() - 0.5f, bar.getY() - 3.0f, 1.0f, bar.getHeight() + 6.0f);
    if (active)
    {
        const float cents = jlimit (-50.0f, 50.0f, f.cents);
        const float x = bar.getCentreX() + cents / 50.0f * bar.getWidth() * 0.5f;
        g.setColour (std::abs (cents) < 10.0f ? ui::good : ui::harm2);
        g.fillEllipse (x - 6.0f, bar.getCentreY() - 6.0f, 12.0f, 12.0f);
        g.setFont (FontOptions (12.0f));
        g.setColour (ui::dim);
        g.drawText ("input " + String (cents > 0 ? "+" : "") + String (roundToInt (cents)) + " cents",
                    meter.removeFromTop (20.0f), Justification::centred);
    }
    else
    {
        g.setFont (FontOptions (12.0f));
        g.setColour (ui::dim);
        g.drawText ("waiting for voice", meter.removeFromTop (20.0f), Justification::centred);
    }

    // panels
    for (auto pr : { correctionPanel, harmonyPanel })
    {
        g.setColour (ui::panel);
        g.fillRoundedRectangle (pr.toFloat(), 10.0f);
    }
    g.setFont (FontOptions (13.0f, Font::bold));
    g.setColour (ui::accent);
    g.drawText ("CORRECTION", correctionPanel.getX() + 16, correctionPanel.getY() + 10, 200, 18, Justification::left);
    g.setColour (ui::harm1);
    g.drawText ("HARMONY", harmonyPanel.getX() + 16, harmonyPanel.getY() + 10, 200, 18, Justification::left);
}

void SparkTuneEditor::resized()
{
    readoutArea = { kW - 300, 14, 276, 56 };
    graph.setBounds (20, 82, kW - 40, 286);

    // control row
    int y = 380;
    key.label.setBounds (24, y, 40, 30);
    key.box.setBounds (64, y, 74, 30);
    scale.label.setBounds (152, y, 52, 30);
    scale.box.setBounds (204, y, 170, 30);
    learnButton.setBounds (392, y, 112, 30);
    useButton.setBounds (508, y, 84, 30);
    detectLabel.setBounds (598, y, 220, 30);
    midiButton.setBounds (kW - 136, y, 112, 30);
    midiLabel.setBounds (kW - 136 - 210, y + 30, 320, 20);
    midiLabel.setJustificationType (Justification::right);

    // panels
    correctionPanel = { 20, 432, 600, 200 };
    harmonyPanel = { 632, 432, kW - 652, 200 };

    auto placeKnob = [] (Knob& k, int x, int top, int w)
    {
        k.label.setBounds (x, top, w, 16);
        k.slider.setBounds (x + (w - 92) / 2, top + 18, 92, 120);
    };
    const int kw = 96;
    int x = correctionPanel.getX() + 6;
    const int top = correctionPanel.getY() + 40;
    for (auto* k : { &retune, &humanize, &vibrato, &formant, &transpose, &mix })
    {
        placeKnob (*k, x, top, kw + (k == &vibrato ? 14 : 0));
        x += kw + (k == &vibrato ? 14 : 0);
    }

    const int hx = harmonyPanel.getX() + 16;
    harm1.label.setBounds (hx, harmonyPanel.getY() + 40, 70, 28);
    harm1.box.setBounds (hx + 70, harmonyPanel.getY() + 40, 200, 28);
    harm2.label.setBounds (hx, harmonyPanel.getY() + 76, 70, 28);
    harm2.box.setBounds (hx + 70, harmonyPanel.getY() + 76, 200, 28);
    harm1.label.setColour (Label::textColourId, ui::harm1);
    harm2.label.setColour (Label::textColourId, ui::harm2);
    const int ky = harmonyPanel.getY() + 114;
    harmLevel.label.setBounds (hx, ky, 130, 16);
    harmLevel.slider.setBounds (hx, ky + 16, 130, 66);
    harmWidth.label.setBounds (hx + 140, ky, 130, 16);
    harmWidth.slider.setBounds (hx + 140, ky + 16, 130, 66);
    for (auto* k : { &harmLevel, &harmWidth })
    {
        k->slider.setTextBoxStyle (Slider::TextBoxRight, false, 56, 20);
        k->label.setJustificationType (Justification::left);
    }
}
