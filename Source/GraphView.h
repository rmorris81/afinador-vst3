#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Widgets.h"

// Vista gráfica: editor de notas tipo "piano roll".
//
// Mientras Cubase reproduce, el plugin captura el tono de la voz (ver Timeline). Aquí
// se agrupa esa curva en notas, se dibujan sobre la forma de onda y el usuario puede
// arrastrarlas a otra altura. Los cambios se aplican en la siguiente reproducción.
class GraphView : public juce::Component,
                  public juce::SettableTooltipClient,
                  private juce::Timer
{
public:
    explicit GraphView (AfinadorProcessor&);
    ~GraphView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // Detecta la tonalidad de lo capturado y la aplica. Devuelve el nombre o "" si no hay datos.
    juce::String detectKey();
    void resetAllEdits();
    void zoomToFit();
    int getNumEdits() const { return (int) processor.getNoteEdits().size(); }
    const std::vector<DetectedNote>& getNotes() const { return notes; }
    void refreshNow() { rebuildNotes(); repaint(); }
    void setVisibleSeconds (double start, double length)
    {
        viewStart = start / Timeline::kFrameSeconds;
        viewLen = length / Timeline::kFrameSeconds;
        repaint();
    }

    static juce::String keyDisplayName (int key);   // "Re (D)"
    static juce::String noteName (int midi);        // "D4"

private:
    enum class Snap { scale, semitone, free };

    void timerCallback() override;
    void rebuildNotes();
    void fitPitchRange();
    void updateSnapButton();

    // Geometría
    float xForFrame (double frame) const;
    double frameForX (float x) const;
    float yForMidi (float midi) const;
    float midiForY (float y) const;
    float rowHeight() const;
    juce::Rectangle<float> noteRect (const DetectedNote&) const;
    int noteAt (juce::Point<float>) const;

    void drawRuler (juce::Graphics&);
    void drawKeys (juce::Graphics&);
    void drawRoll (juce::Graphics&);
    void drawLyricsLane (juce::Graphics&);
    void drawTransport (juce::Graphics&);
    void drawOverview (juce::Graphics&);

    void applyTargets (const std::vector<std::pair<int, float>>& noteTargets, const juce::String& actionName);
    void showNoteMenu (int noteIndex);
    void scrollToFrame (double frame);
    void setViewLength (double len, double anchorFrame, float anchorRatio);

    AfinadorProcessor& processor;

    std::vector<DetectedNote> notes;
    uint32_t builtVersion = 0;
    int builtKey = -1, builtScale = -1;
    size_t builtEdits = (size_t) -1;
    int captureLength = 0;
    double lastRebuildMs = 0.0;

    // Vista
    double viewStart = 0.0, viewLen = 10.0 / Timeline::kFrameSeconds;   // en cuadros
    float pitchLo = 52.0f, pitchHi = 76.0f;
    bool userMovedPitch = false, didInitialFit = false;

    // Interacción
    std::vector<int> selection;
    int hoverNote = -1;
    enum class Drag { none, notes, pan, overview } drag = Drag::none;
    std::vector<float> dragOriginal;
    std::vector<float> dragPreview;    // nota destino mostrada durante el arrastre
    float dragStartY = 0.0f;
    double dragStartView = 0.0;
    float dragStartX = 0.0f;
    Snap snap = Snap::scale;

    // Zonas
    juce::Rectangle<int> rulerArea, keysArea, rollArea, lyricsArea, transportArea, overviewArea, timeArea;

    IconButton toStartButton { "Ir al inicio de la captura", IconButton::Icon::toStart };
    IconButton captureButton { juce::String (juce::CharPointer_UTF8 ("Capturar la voz mientras suena la canci" "\xc3\xb3" "n")), IconButton::Icon::record };
    IconButton followButton { juce::String (juce::CharPointer_UTF8 ("Seguir la reproducci" "\xc3\xb3" "n")), IconButton::Icon::follow };
    IconButton zoomOutButton { "Alejar", IconButton::Icon::zoomOut };
    IconButton zoomInButton { "Acercar", IconButton::Icon::zoomIn };
    IconButton zoomFitButton { "Ver toda la captura", IconButton::Icon::zoomFit };
    juce::TextButton snapButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GraphView)
};
