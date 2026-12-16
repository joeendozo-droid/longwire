#include "PluginEditor.h"

namespace colours
{
    const juce::Colour bg      { 0xff15171a };
    const juce::Colour panel   { 0xff1f2226 };
    const juce::Colour steel   { 0xff9aa3ad };
    const juce::Colour accent  { 0xffe08a2e };   // warm amber, like a glowing pickup
    const juce::Colour text    { 0xffd9dde2 };
    const juce::Colour dim     { 0xff6c737c };
}

LongwireLookAndFeel::LongwireLookAndFeel()
{
    setColour (juce::Label::textColourId, colours::text);
    setColour (juce::ComboBox::backgroundColourId, colours::panel);
    setColour (juce::ComboBox::outlineColourId, colours::dim);
    setColour (juce::ComboBox::textColourId, colours::text);
    setColour (juce::ComboBox::arrowColourId, colours::accent);
    setColour (juce::PopupMenu::backgroundColourId, colours::panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha (0.35f));
    setColour (juce::Slider::textBoxTextColourId, colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void LongwireLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                            float start, float end, juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float radius = std::min (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    const float angle = start + pos * (end - start);

    juce::Path track; track.addCentredArc (c.x, c.y, radius, radius, 0, start, end, true);
    g.setColour (colours::dim.withAlpha (0.5f));
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path val; val.addCentredArc (c.x, c.y, radius, radius, 0, start, angle, true);
    g.setColour (colours::accent);
    g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float inner = radius * 0.72f;
    g.setGradientFill (juce::ColourGradient (colours::steel.brighter (0.3f), c.x - inner, c.y - inner,
                                             colours::steel.darker (1.2f), c.x + inner, c.y + inner, false));
    g.fillEllipse (c.x - inner, c.y - inner, inner * 2, inner * 2);

    juce::Path ptr; ptr.addRoundedRectangle (-1.5f, -inner, 3.0f, inner * 0.55f, 1.0f);
    g.setColour (colours::bg);
    g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

LongwireEditor::Knob* LongwireEditor::addKnob (const juce::String& id, const juce::String& text)
{
    auto k = std::make_unique<Knob>();
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 14);
    k->slider.setLookAndFeel (&lnf);
    k->label.setText (text, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
    knobs.push_back (std::move (k));
    return knobs.back().get();
}

LongwireEditor::LongwireEditor (LongwireProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    sections = {
        { "STRIKE",  { addKnob ("hardness", "Hardness"), addKnob ("strikePos", "Position"), addKnob ("scrape", "Scrape") } },
        { "WIRE",    { addKnob ("decay", "Decay"), addKnob ("damp", "Release"), addKnob ("bright", "Bright"), addKnob ("stiff", "Stiffness") } },
        { "BEAM",    { addKnob ("sympathy", "Sympathy"), addKnob ("root", "Root"), addKnob ("detune", "Detune"),
                       addKnob ("body", "Body"), addKnob ("bodyDecay", "Body Decay") } },
        { "PICKUPS", { addKnob ("pickup", "Position"), addKnob ("spread", "Spread") } },
        { "MOTION",  { addKnob ("slide", "Slide"), addKnob ("slideTime", "Slide Time"), addKnob ("bendRange", "Bend") } },
        { "AMP",     { addKnob ("drive", "Drive"), addKnob ("sub", "Sub"), addKnob ("tone", "Tone") } },
        { "SPACE",   { addKnob ("verbSize", "Size"), addKnob ("verbDecay", "Decay"), addKnob ("verbMix", "Mix"),
                       addKnob ("output", "Output") } },
    };

    tuningBox.addItemList ({ "D Unison", "D Octaves", "Fifths", "Off" }, 1);
    addAndMakeVisible (tuningBox);
    tuningAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "tuning", tuningBox);

    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    setSize (900, 500);
}

LongwireEditor::~LongwireEditor()
{
    for (auto& k : knobs) k->slider.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void LongwireEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::bg);

    // the beam: a long brushed-metal bar with wires across the header
    auto beam = juce::Rectangle<float> (20, 58, (float) getWidth() - 40, 26);
    g.setGradientFill (juce::ColourGradient (colours::steel.brighter (0.2f), 0, beam.getY(),
                                             colours::steel.darker (1.5f), 0, beam.getBottom(), false));
    g.fillRoundedRectangle (beam, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    for (int i = 0; i < 13; ++i)
    {
        const float yy = beam.getY() + 3.0f + (float) i * 1.6f;
        g.drawLine (beam.getX() + 6, yy, beam.getRight() - 6, yy, 0.6f);
    }
    g.setColour (colours::accent.withAlpha (0.8f));
    g.fillRoundedRectangle (beam.getX() + beam.getWidth() * 0.12f, beam.getY() - 2, 34, beam.getHeight() + 4, 3.0f);
    g.fillRoundedRectangle (beam.getX() + beam.getWidth() * 0.20f, beam.getY() - 2, 34, beam.getHeight() + 4, 3.0f);

    g.setColour (colours::text);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("LONGWIRE", 22, 10, 300, 40, juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("beam instrument  /  1972 Studios", 175, 22, 260, 20, juce::Justification::centredLeft);

    for (auto& s : sections)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (s.area.toFloat(), 6.0f);
        g.setColour (colours::accent);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (s.title, s.area.withHeight (20).reduced (8, 0), juce::Justification::centredLeft);
    }
    g.setColour (colours::dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("Bank tuning", tuningBox.getBounds().translated (0, -16).withHeight (14), juce::Justification::centredLeft);
}

void LongwireEditor::resized()
{
    presetBox.setBounds (getWidth() - 220, 16, 200, 26);

    const int knobW = 72, knobH = 92, pad = 8;
    auto place = [&] (Section& s, int x, int y)
    {
        const int w = (int) s.knobs.size() * knobW + pad * 2;
        s.area = { x, y, w, knobH + 26 };
        int kx = x + pad;
        for (auto* k : s.knobs)
        {
            k->label.setBounds (kx, y + 20, knobW, 14);
            k->slider.setBounds (kx, y + 34, knobW, knobH - 14);
            kx += knobW;
        }
        return w;
    };

    int y = 100, x = 20;
    x += place (sections[0], x, y) + 10;
    x += place (sections[1], x, y) + 10;
    x += place (sections[3], x, y);
    y += knobH + 40; x = 20;
    x += place (sections[2], x, y) + 10;
    x += place (sections[4], x, y) + 10;
    tuningBox.setBounds (x + 10, y + 50, 150, 26);
    y += knobH + 40; x = 20;
    x += place (sections[5], x, y) + 10;
    place (sections[6], x, y);
}
