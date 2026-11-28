#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Palette
{
    inline const juce::Colour background   { 0xff0a0c10 };
    inline const juce::Colour panel        { 0xff10131a };
    inline const juce::Colour panelLine    { 0xff1f2430 };
    inline const juce::Colour text         { 0xffe8ecf4 };
    inline const juce::Colour textDim      { 0xff8a93a6 };
    inline const juce::Colour accent       { 0xffcfe0ff };
    inline const juce::Colour accentDim    { 0xff5d7bb3 };
    inline const juce::Colour track        { 0xff232838 };
    inline const juce::Colour raised       { 0xff262c3a };
    inline const juce::Colour grid         { 0xff171b24 };
}

class AfinadorLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AfinadorLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Font getPopupMenuFont() override;
};
