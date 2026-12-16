#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class LongwireLookAndFeel : public juce::LookAndFeel_V4
{
public:
    LongwireLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider&) override;
};

class LongwireEditor : public juce::AudioProcessorEditor
{
public:
    explicit LongwireEditor (LongwireProcessor&);
    ~LongwireEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider; juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    struct Section { juce::String title; std::vector<Knob*> knobs; juce::Rectangle<int> area; };

    Knob* addKnob (const juce::String& id, const juce::String& text);

    LongwireProcessor& proc;
    LongwireLookAndFeel lnf;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Section> sections;
    juce::ComboBox tuningBox, presetBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tuningAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LongwireEditor)
};
