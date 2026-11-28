#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "LookAndFeel.h"
#include "Widgets.h"
#include "GraphView.h"

// Vista automática: curva de tono (detectada y corregida) con el dial de afinación encima.
class TuneDisplay : public juce::Component, private juce::Timer
{
public:
    explicit TuneDisplay (AfinadorProcessor&);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { if (isShowing()) repaint(); }
    void drawCurves (juce::Graphics&, juce::Rectangle<float>);
    void drawDial (juce::Graphics&, juce::Rectangle<float>);

    AfinadorProcessor& processor;
    float centreMidi = 60.0f;   // centro vertical de la curva, sigue a la voz suavemente
    float shownCents = 0.0f;
};

// Pestaña "Avanzado": ajustes finos y ayuda
class AdvancedPage : public juce::Component, private juce::Timer
{
public:
    explicit AdvancedPage (AfinadorProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

    LabeledKnob sensitivity { "Umbral de voz" }, vibrato { "Vibrato" }, formant { "Formantes" }, mix { "Mezcla" };

private:
    void timerCallback() override { if (isShowing()) repaint(); }
    AfinadorProcessor& processor;
    juce::Rectangle<int> infoArea, helpArea;
};

class AfinadorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AfinadorEditor (AfinadorProcessor&);
    ~AfinadorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void showPage (int index);
    void applyPreset (int index);
    void showSettingsMenu();
    void attachKnob (LabeledKnob&, const char* id, std::function<juce::String (double)> format);

    AfinadorProcessor& processor;
    AfinadorLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    // Encabezado
    SegmentedTabs tabs;
    IconButton undoButton { "Deshacer", IconButton::Icon::undo };
    IconButton redoButton { "Rehacer", IconButton::Icon::redo };
    IconButton settingsButton { "Opciones", IconButton::Icon::gear };
    juce::ComboBox presetBox;

    // Panel izquierdo (siempre visible)
    LabeledKnob retune { "Velocidad" }, tolerance { "Tolerancia" }, humanize { "Humanizar" };
    SectionLabel keyLabel { "Tonalidad" }, scaleLabel { "Escala" };
    juce::ComboBox keyBox, scaleBox;

    // Páginas
    TuneDisplay tuneDisplay;
    LabeledKnob autoVibrato { "Vibrato" }, autoFormant { "Formantes" };
    GraphView graph;
    AdvancedPage advanced;

    // Barra inferior
    juce::TextButton correctionButton { juce::String (juce::CharPointer_UTF8 ("Correcci" "\xc3\xb3" "n")) }, detectKeyButton { "Detectar tonalidad" }, resetNotesButton { "Restablecer notas" };
    juce::Slider mixSlider, outputSlider;
    SectionLabel mixLabel { "Mezcla" };
    IconButton outputIcon { "Volumen de salida", IconButton::Icon::wave };

    std::unique_ptr<ComboAttachment> keyAtt, scaleAtt;
    std::unique_ptr<ButtonAttachment> activeAtt;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAtts;

    juce::Rectangle<int> headerArea, sidebarArea, mainArea, bottomArea;
    juce::String statusText;
    double statusUntil = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfinadorEditor)
};
