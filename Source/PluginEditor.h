#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "LookAndFeel.h"

// Vista central: curva de tono (detectada y corregida) con el dial de afinación encima.
class TuneDisplay : public juce::Component, private juce::Timer
{
public:
    explicit TuneDisplay (AfinadorProcessor&);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    void drawCurves (juce::Graphics&, juce::Rectangle<float>);
    void drawDial (juce::Graphics&, juce::Rectangle<float>);

    AfinadorProcessor& processor;
    float centreMidi = 60.0f;   // centro vertical de la curva, sigue a la voz suavemente
    float shownCents = 0.0f;
};

// Perilla con su título arriba y el valor abajo
struct LabeledKnob : public juce::Component
{
    LabeledKnob (const juce::String& title);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::String title;
    juce::Slider slider;
};

class AfinadorEditor : public juce::AudioProcessorEditor
{
public:
    explicit AfinadorEditor (AfinadorProcessor&);
    ~AfinadorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    AfinadorProcessor& processor;
    AfinadorLookAndFeel lnf;

    TuneDisplay display;
    juce::ComboBox keyBox, scaleBox;
    LabeledKnob retune { "VELOCIDAD" }, humanize { "HUMANIZAR" }, vibrato { "VIBRATO" },
                tolerance { "TOLERANCIA" }, formant { "FORMANTES" }, mix { "MEZCLA" };

    std::unique_ptr<ComboAttachment> keyAtt, scaleAtt;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAtts;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfinadorEditor)
};
