#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

//==============================================================================
// Potentiomètres noirs à jupe crantée, repère blanc (dessin original PLEXIS Labs)
class ZLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ZLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

//==============================================================================
// Commutateur au pied : écrou hexagonal chromé + bouton
class FootSwitch : public juce::Button
{
public:
    FootSwitch();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

//==============================================================================
class PlexisZDriveEditor : public juce::AudioProcessorEditor
{
public:
    explicit PlexisZDriveEditor (PlexisZDriveProcessor&);
    ~PlexisZDriveEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kWidth = 360, kHeight = 640;

private:
    void setupKnob (juce::Slider&);
    void buildBrushedMetal();
    void drawKnobLabel (juce::Graphics&, const juce::Slider&, const juce::String&);
    void drawYinYang (juce::Graphics&);
    void drawJack (juce::Graphics&, juce::Point<float> centre, bool left);

    PlexisZDriveProcessor& processor;
    ZLookAndFeel lnf;

    juce::Slider volumeKnob, gainKnob, toneKnob, voiceKnob;
    FootSwitch footSwitch;
    bool ledOn = true;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAtt> volumeAtt, gainAtt, toneAtt, voiceAtt;
    std::unique_ptr<ButtonAtt> activeAtt;
    std::unique_ptr<juce::ParameterAttachment> ledAtt;

    juce::Image brushed;
    juce::Rectangle<float> face;
    juce::Point<float> yinCentre;
    float yinRadius = 68.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlexisZDriveEditor)
};
