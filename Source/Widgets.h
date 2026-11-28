#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"

// Botón con un ícono dibujado (sin imágenes externas)
class IconButton : public juce::Button
{
public:
    enum class Icon { undo, redo, gear, toStart, record, follow, zoomIn, zoomOut, zoomFit, wave, trash };

    IconButton (const juce::String& name, Icon i) : juce::Button (name), icon (i) { setTooltip (name); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    bool framed = false;     // dibuja un fondo redondeado (barra de transporte)

private:
    Icon icon;
};

// Pestañas centradas del encabezado ("Automático | Gráfico | Avanzado")
class SegmentedTabs : public juce::Component
{
public:
    void setNames (juce::StringArray n) { names = std::move (n); repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    void setSelected (int index, bool notify);
    int getSelected() const noexcept { return selected; }
    std::function<void (int)> onChange;

private:
    juce::Rectangle<float> tabBounds (int i) const;
    juce::StringArray names;
    int selected = 0, hover = -1;
};

// Perilla con título arriba y valor abajo
struct LabeledKnob : public juce::Component
{
    explicit LabeledKnob (const juce::String& title);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::String title;
    juce::Slider slider;
};

// Título pequeño de sección
struct SectionLabel : public juce::Component
{
    explicit SectionLabel (const juce::String& t) : text (t) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (Palette::textDim);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText (text, getLocalBounds(), juce::Justification::centredLeft);
    }
    juce::String text;
};

// Logo propio: barras de ecualizador + nombre espaciado
void drawLogo (juce::Graphics&, juce::Rectangle<float> area);
