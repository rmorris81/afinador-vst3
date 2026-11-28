#include "PluginEditor.h"

using namespace juce;

namespace
{
    const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    String noteName (float midi)
    {
        const int m = (int) std::round (midi);
        return String (noteNames[((m % 12) + 12) % 12]);
    }

    struct Preset
    {
        const char* name;
        float retune, humanize, vibrato, tolerance;
    };
    const Preset kPresets[] = {
        { "Voz natural",      40.0f, 45.0f, 100.0f, 10.0f },
        { "Voz moderna",      15.0f, 25.0f,  80.0f,  0.0f },
        { "Pop brillante",     8.0f, 15.0f,  60.0f,  0.0f },
        { "Correcci" "\xc3\xb3" "n sutil", 90.0f, 60.0f, 100.0f, 20.0f },
        { "Coros",            25.0f, 30.0f,  70.0f,  5.0f },
        { "Efecto rob" "\xc3\xb3" "tico",   0.0f,  0.0f,   0.0f,  0.0f },
    };
}

// ================= TuneDisplay =================

TuneDisplay::TuneDisplay (AfinadorProcessor& p) : processor (p)
{
    startTimerHz (30);
}

void TuneDisplay::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawCurves (g, r);
    const float d = jmin (r.getWidth(), r.getHeight()) * 0.78f;
    drawDial (g, Rectangle<float> (d, d).withCentre (r.getCentre()));
}

void TuneDisplay::drawCurves (Graphics& g, Rectangle<float> r)
{
    const int n = AfinadorProcessor::kHistory;
    const int w = processor.historyWrite.load (std::memory_order_acquire);

    // Centro vertical: sigue la última nota detectada
    for (int k = 1; k <= 8; ++k)
    {
        const float m = processor.historyDetected[(size_t) ((w - k + n) % n)].load (std::memory_order_relaxed);
        if (m > 0.0f) { centreMidi += 0.08f * (m - centreMidi); break; }
    }
    const float range = 7.0f; // semitonos arriba y abajo
    auto yFor = [&] (float midi) { return r.getCentreY() - (midi - centreMidi) / range * r.getHeight() * 0.5f; };

    // Líneas de semitono
    g.setColour (Palette::panelLine.withAlpha (0.5f));
    for (int m = (int) std::floor (centreMidi - range); m <= (int) std::ceil (centreMidi + range); ++m)
        g.drawHorizontalLine ((int) yFor ((float) m), r.getX(), r.getRight());

    auto buildPath = [&] (std::array<std::atomic<float>, AfinadorProcessor::kHistory>& hist)
    {
        Path p;
        bool drawing = false;
        for (int i = 0; i < n; ++i)
        {
            const float m = hist[(size_t) ((w + i) % n)].load (std::memory_order_relaxed);
            const float x = r.getX() + r.getWidth() * (float) i / (float) (n - 1);
            if (m <= 0.0f) { drawing = false; continue; }
            const float y = yFor (m);
            if (! drawing) { p.startNewSubPath (x, y); drawing = true; }
            else p.lineTo (x, y);
        }
        return p;
    };

    g.setColour (Palette::textDim.withAlpha (0.45f));
    g.strokePath (buildPath (processor.historyDetected), PathStrokeType (1.2f));

    auto corrected = buildPath (processor.historyCorrected);
    g.setColour (Palette::accent.withAlpha (0.18f));
    g.strokePath (corrected, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Palette::accent);
    g.strokePath (corrected, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

void TuneDisplay::drawDial (Graphics& g, Rectangle<float> r)
{
    const auto c = r.getCentre();
    const float radius = r.getWidth() * 0.5f;

    // Fondo del dial
    ColourGradient bg (Colour (0xf0151924), c.x, c.y - radius, Colour (0xf0080a0e), c.x, c.y + radius, false);
    g.setGradientFill (bg);
    g.fillEllipse (r);
    g.setColour (Palette::panelLine);
    g.drawEllipse (r, 1.2f);

    // Escala de -50 a +50 cents en un arco de 270 grados
    const float start = -MathConstants<float>::pi * 0.75f, end = MathConstants<float>::pi * 0.75f;
    for (int i = 0; i <= 50; ++i)
    {
        const float a = start + (end - start) * (float) i / 50.0f;
        const float len = (i % 5 == 0) ? radius * 0.08f : radius * 0.04f;
        const float r0 = radius * 0.9f, r1 = r0 - len;
        g.setColour (i == 25 ? Palette::text : Palette::textDim.withAlpha (0.6f));
        g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.0f);
    }

    const float note = processor.displayNote.load (std::memory_order_relaxed);
    const bool voiced = note >= 0.0f;
    const float cents = processor.displayCents.load (std::memory_order_relaxed);
    shownCents += 0.25f * ((voiced ? cents : 0.0f) - shownCents);

    // Arco del desvío actual
    const float mid = (start + end) * 0.5f;
    const float a = mid + jlimit (-1.0f, 1.0f, shownCents / 50.0f) * (end - start) * 0.5f;
    Path arc;
    arc.addCentredArc (c.x, c.y, radius * 0.78f, radius * 0.78f, 0.0f, jmin (mid, a), jmax (mid, a), true);
    g.setColour (Palette::accent.withAlpha (0.25f));
    g.strokePath (arc, PathStrokeType (radius * 0.07f, PathStrokeType::curved, PathStrokeType::butt));
    g.setColour (Palette::accent);
    g.strokePath (arc, PathStrokeType (radius * 0.03f, PathStrokeType::curved, PathStrokeType::butt));

    // Nota y cents
    g.setColour (Palette::text);
    g.setFont (Font (FontOptions (radius * 0.42f)));
    g.drawText (voiced ? noteName (note) : String ("-"), r.withSizeKeepingCentre (radius * 1.4f, radius * 0.5f).translated (0, -radius * 0.08f),
                Justification::centred);
    g.setFont (Font (FontOptions (radius * 0.13f)));
    g.setColour (Palette::textDim);
    g.drawText (voiced ? String (shownCents, 1) + " ct" : String ("sin voz"),
                r.withSizeKeepingCentre (radius, radius * 0.2f).translated (0, radius * 0.28f), Justification::centred);
    g.setFont (Font (FontOptions (radius * 0.09f)).withExtraKerningFactor (0.15f));
    g.drawText (CharPointer_UTF8 ("AFINACI\xc3\x93N"), r.withSizeKeepingCentre (radius, radius * 0.2f).translated (0, radius * 0.62f), Justification::centred);
}

// ================= AdvancedPage =================

AdvancedPage::AdvancedPage (AfinadorProcessor& p) : processor (p)
{
    for (auto* k : { &sensitivity, &vibrato, &formant, &mix })
        addAndMakeVisible (k);
    startTimerHz (4);
}

void AdvancedPage::resized()
{
    auto r = getLocalBounds().reduced (28, 24);
    auto knobs = r.removeFromTop (jmin (190, r.getHeight() / 2));
    const int w = knobs.getWidth() / 4;
    for (auto* k : { &sensitivity, &vibrato, &formant, &mix })
        k->setBounds (knobs.removeFromLeft (w).withSizeKeepingCentre (jmin (150, w), knobs.getHeight()));
    r.removeFromTop (20);
    infoArea = r.removeFromLeft (r.getWidth() / 2 - 10);
    r.removeFromLeft (20);
    helpArea = r;
}

void AdvancedPage::paint (Graphics& g)
{
    auto drawCard = [&] (Rectangle<int> area, const String& title, const StringArray& lines)
    {
        auto c = area.toFloat();
        g.setColour (Palette::panel.darker (0.15f));
        g.fillRoundedRectangle (c, 10.0f);
        g.setColour (Palette::panelLine);
        g.drawRoundedRectangle (c.reduced (0.5f), 10.0f, 1.0f);
        auto inner = area.reduced (18, 14);
        g.setColour (Palette::text);
        g.setFont (Font (FontOptions (16.0f)));
        g.drawText (title, inner.removeFromTop (24), Justification::centredLeft);
        inner.removeFromTop (6);
        g.setFont (Font (FontOptions (14.0f)));
        for (const auto& line : lines)
        {
            g.setColour (Palette::textDim.brighter (0.15f));
            const int h = line.length() > 70 ? 38 : 21;
            g.drawFittedText (line, inner.removeFromTop (h), Justification::topLeft, 2);
        }
    };

    const double latency = processor.getLatencySamples() / jmax (1.0, processor.getSampleRate());
    const int captured = processor.timeline.length.load();
    drawCard (infoArea, "Estado", {
        String ("Detector de tono: ") + (processor.isDetectorReady() ? "SwiftF0 (red neuronal) activo" : "YIN (respaldo)"),
        "Motor de cambio de tono: Signalsmith Stretch",
        "Latencia informada al DAW: " + String (latency, 2) + " s (Cubase la compensa sola)",
        "Captura: " + String (captured * Timeline::kFrameSeconds, 1) + " s   |   Notas editadas: " + String ((int) processor.getNoteEdits().size()),
        juce::String (juce::CharPointer_UTF8 ("Versi" "\xc3\xb3" "n ")) + String (JucePlugin_VersionString) });

    drawCard (helpArea, juce::String (juce::CharPointer_UTF8 ("C" "\xc3\xb3" "mo usar la vista gr" "\xc3\xa1" "fica")), {
        juce::String (juce::CharPointer_UTF8 ("1. Inserta Afinador en la pista de voz y reproduce la canci" "\xc3\xb3" "n: las notas se dibujan solas.")),
        juce::String (juce::CharPointer_UTF8 ("2. Arrastra una nota hacia arriba o abajo. Con Opci" "\xc3\xb3" "n (Alt) se mueve en cents.")),
        "3. Vuelve a reproducir: el cambio se escucha y se guarda con el proyecto.",
        juce::String (juce::CharPointer_UTF8 ("Doble clic en una nota la devuelve a autom" "\xc3\xa1" "tico. Clic derecho: m" "\xc3\xa1" "s opciones.")),
        juce::String (juce::CharPointer_UTF8 ("Rueda: desplazar. Cmd + rueda: zoom. May" "\xc3\xba" "s + rueda: subir o bajar.")) });
}

// ================= Editor =================

AfinadorEditor::AfinadorEditor (AfinadorProcessor& p)
    : AudioProcessorEditor (&p), processor (p), tuneDisplay (p), graph (p), advanced (p)
{
    setLookAndFeel (&lnf);

    // Encabezado
    tabs.setNames ({ juce::String (juce::CharPointer_UTF8 ("Autom" "\xc3\xa1" "tico")), juce::String (juce::CharPointer_UTF8 ("Gr" "\xc3\xa1" "fico")), "Avanzado" });
    addAndMakeVisible (tabs);
    tabs.onChange = [this] (int i) { showPage (i); };
    for (auto* b : { &undoButton, &redoButton, &settingsButton })
        addAndMakeVisible (b);
    undoButton.onClick = [this] { processor.undoManager.undo(); };
    redoButton.onClick = [this] { processor.undoManager.redo(); };
    settingsButton.onClick = [this] { showSettingsMenu(); };

    int id = 1;
    for (const auto& preset : kPresets)
        presetBox.addItem (String::fromUTF8 (preset.name), id++);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.onChange = [this] { applyPreset (presetBox.getSelectedItemIndex()); };
    addAndMakeVisible (presetBox);

    // Panel izquierdo
    attachKnob (retune, ParamIDs::retune, [] (double v) { return String (v, v < 10.0 ? 1 : 0) + " ms"; });
    attachKnob (tolerance, ParamIDs::tolerance, [] (double v) { return String ((int) std::round (v)) + " ct"; });
    attachKnob (humanize, ParamIDs::humanize, [] (double v) { return String ((int) std::round (v)) + " %"; });
    retune.slider.setTooltip (juce::String (juce::CharPointer_UTF8 ("Qu" "\xc3\xa9" " tan r" "\xc3\xa1" "pido se lleva la voz a la nota. 0 ms = efecto rob" "\xc3\xb3" "tico; 20 a 80 ms suena natural.")));
    tolerance.slider.setTooltip (juce::String (juce::CharPointer_UTF8 ("Desafinaciones menores a este valor (en cents) se dejan como est" "\xc3\xa1" "n.")));
    humanize.slider.setTooltip (juce::String (juce::CharPointer_UTF8 ("Suaviza la correcci" "\xc3\xb3" "n en las notas largas para que suene menos artificial.")));

    for (int k = 0; k < 12; ++k)
        keyBox.addItem (GraphView::keyDisplayName (k), k + 1);
    scaleBox.addItemList ({ juce::String (juce::CharPointer_UTF8 ("Crom" "\xc3\xa1" "tica")), "Mayor", "Menor", juce::String (juce::CharPointer_UTF8 ("Pentat" "\xc3\xb3" "nica mayor")), juce::String (juce::CharPointer_UTF8 ("Pentat" "\xc3\xb3" "nica menor")), "Blues" }, 1);
    for (auto* c : { (Component*) &keyLabel, (Component*) &scaleLabel, (Component*) &keyBox, (Component*) &scaleBox })
        addAndMakeVisible (c);
    keyAtt = std::make_unique<ComboAttachment> (p.params, ParamIDs::key, keyBox);
    scaleAtt = std::make_unique<ComboAttachment> (p.params, ParamIDs::scale, scaleBox);

    // Páginas
    addChildComponent (tuneDisplay);
    addChildComponent (graph);
    addChildComponent (advanced);
    attachKnob (autoVibrato, ParamIDs::vibrato, [] (double v) { return String ((int) std::round (v)) + " %"; });
    attachKnob (autoFormant, ParamIDs::formant, [] (double v) { return String (v, 1) + " st"; });
    autoVibrato.setVisible (false);
    autoFormant.setVisible (false);
    autoVibrato.slider.setTooltip (juce::String (juce::CharPointer_UTF8 ("Cu" "\xc3\xa1" "nto del vibrato natural de la voz se conserva.")));
    autoFormant.slider.setTooltip ("Cambia el timbre de la voz sin cambiar la nota.");

    auto attachInner = [&] (LabeledKnob& k, const char* pid, std::function<String (double)> f)
    {
        sliderAtts.push_back (std::make_unique<SliderAttachment> (p.params, pid, k.slider));
        k.slider.textFromValueFunction = std::move (f);
        k.slider.updateText();
    };
    attachInner (advanced.sensitivity, ParamIDs::sensitivity, [] (double v) { return String ((int) std::round (v)) + " %"; });
    attachInner (advanced.vibrato, ParamIDs::vibrato, [] (double v) { return String ((int) std::round (v)) + " %"; });
    attachInner (advanced.formant, ParamIDs::formant, [] (double v) { return String (v, 1) + " st"; });
    attachInner (advanced.mix, ParamIDs::mix, [] (double v) { return String ((int) std::round (v)) + " %"; });
    advanced.sensitivity.slider.setTooltip (juce::String (juce::CharPointer_UTF8 ("Confianza m" "\xc3\xad" "nima del detector para considerar que hay voz. S" "\xc3\xba" "belo si corrige ruidos o respiraciones.")));

    // Barra inferior
    correctionButton.setClickingTogglesState (true);
    correctionButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Enciende o apaga la correcci" "\xc3\xb3" "n para comparar con la voz original.")));
    activeAtt = std::make_unique<ButtonAttachment> (p.params, ParamIDs::active, correctionButton);
    detectKeyButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Analiza lo capturado en la vista gr" "\xc3\xa1" "fica y elige la tonalidad y escala.")));
    detectKeyButton.onClick = [this]
    {
        const auto result = graph.detectKey();
        statusText = result.isEmpty() ? String (juce::String (juce::CharPointer_UTF8 ("Reproduce la canci" "\xc3\xb3" "n primero para poder detectar la tonalidad")))
                                      : "Tonalidad detectada: " + result;
        statusUntil = Time::getMillisecondCounterHiRes() + 5000.0;
        repaint();
    };
    resetNotesButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Devuelve todas las notas editadas a autom" "\xc3\xa1" "tico.")));
    resetNotesButton.onClick = [this] { graph.resetAllEdits(); };
    for (auto* b : { &correctionButton, &detectKeyButton, &resetNotesButton })
        addAndMakeVisible (b);

    mixSlider.setSliderStyle (Slider::LinearHorizontal);
    mixSlider.setTextBoxStyle (Slider::TextBoxRight, false, 56, 24);
    sliderAtts.push_back (std::make_unique<SliderAttachment> (p.params, ParamIDs::mix, mixSlider));
    mixSlider.textFromValueFunction = [] (double v) { return String ((int) std::round (v)) + " %"; };
    mixSlider.updateText();
    mixSlider.setTooltip ("Mezcla entre la voz original (0 %) y la corregida (100 %).");
    addAndMakeVisible (mixSlider);
    addAndMakeVisible (mixLabel);

    outputSlider.setSliderStyle (Slider::LinearHorizontal);
    outputSlider.setTextBoxStyle (Slider::TextBoxRight, false, 64, 24);
    sliderAtts.push_back (std::make_unique<SliderAttachment> (p.params, ParamIDs::output, outputSlider));
    outputSlider.textFromValueFunction = [] (double v) { return String (v, 1) + " dB"; };
    outputSlider.setDoubleClickReturnValue (true, 0.0);
    outputSlider.updateText();
    outputSlider.setTooltip ("Volumen de salida (doble clic: 0 dB).");
    addAndMakeVisible (outputSlider);
    for (auto* sl : { &mixSlider, &outputSlider })
        sl->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    outputIcon.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (outputIcon);

    // Deshacer: cada clic empieza una nueva acción
    addMouseListener (this, true);

    setResizable (true, true);
    setResizeLimits (1000, 640, 2000, 1300);
    setSize (processor.uiWidth >= 1000 ? processor.uiWidth : 1220,
             processor.uiHeight >= 640 ? processor.uiHeight : 740);

    tabs.setSelected (processor.uiTab, false);
    showPage (processor.uiTab);
    startTimerHz (10);
}

AfinadorEditor::~AfinadorEditor()
{
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

void AfinadorEditor::attachKnob (LabeledKnob& k, const char* id, std::function<String (double)> format)
{
    addAndMakeVisible (k);
    sliderAtts.push_back (std::make_unique<SliderAttachment> (processor.params, id, k.slider));
    k.slider.textFromValueFunction = std::move (format);
    k.slider.updateText();
}

void AfinadorEditor::mouseDown (const MouseEvent&)
{
    processor.undoManager.beginNewTransaction();
}

void AfinadorEditor::timerCallback()
{
    undoButton.setEnabled (processor.undoManager.canUndo());
    redoButton.setEnabled (processor.undoManager.canRedo());
    resetNotesButton.setEnabled (graph.getNumEdits() > 0);
    if (statusUntil > 0.0 && Time::getMillisecondCounterHiRes() > statusUntil)
    {
        statusUntil = 0.0;
        statusText.clear();
        repaint();
    }
}

void AfinadorEditor::showPage (int index)
{
    processor.uiTab = index;
    tuneDisplay.setVisible (index == 0);
    autoVibrato.setVisible (index == 0);
    autoFormant.setVisible (index == 0);
    graph.setVisible (index == 1);
    advanced.setVisible (index == 2);
    resized();
    repaint();
}

void AfinadorEditor::applyPreset (int index)
{
    if (index < 0 || index >= (int) std::size (kPresets)) return;
    const auto& preset = kPresets[index];
    processor.undoManager.beginNewTransaction ("Preset");
    auto set = [&] (const char* id, float value)
    {
        if (auto* prm = processor.params.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
    };
    set (ParamIDs::retune, preset.retune);
    set (ParamIDs::humanize, preset.humanize);
    set (ParamIDs::vibrato, preset.vibrato);
    set (ParamIDs::tolerance, preset.tolerance);
}

void AfinadorEditor::showSettingsMenu()
{
    PopupMenu m;
    m.addItem (1, "Capturar la voz mientras suena", true, processor.captureEnabled.load());
    m.addItem (2, juce::String (juce::CharPointer_UTF8 ("Borrar la captura (vista gr" "\xc3\xa1" "fica)")));
    m.addItem (3, "Restablecer todas las notas editadas", ! processor.getNoteEdits().empty());
    m.addSeparator();
    m.addItem (4, juce::String (juce::CharPointer_UTF8 ("Mostrar la letra sobre las notas (pr" "\xc3\xb3" "ximamente)")), false, false);
    m.addSeparator();
    m.addItem (5, "Afinador " + String (JucePlugin_VersionString) + juce::String (juce::CharPointer_UTF8 (" - c" "\xc3\xb3" "digo abierto (AGPLv3)")), false, false);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&settingsButton),
        [safe = Component::SafePointer<AfinadorEditor> (this)] (int r)
        {
            if (safe == nullptr) return;
            auto& self = *safe;
            if (r == 1) self.processor.captureEnabled.store (! self.processor.captureEnabled.load());
            if (r == 2) self.processor.clearCapture();
            if (r == 3) self.graph.resetAllEdits();
            self.repaint();
        });
}

void AfinadorEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff050608));
    auto frame = getLocalBounds().toFloat().reduced (8.0f);
    ColourGradient bg (Colour (0xff0e1118), frame.getX(), frame.getY(), Colour (0xff090b0f), frame.getX(), frame.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (frame, 16.0f);
    g.setColour (Palette::panelLine);
    g.drawRoundedRectangle (frame, 16.0f, 1.0f);

    // Logo propio
    drawLogo (g, headerArea.withTrimmedLeft (28).withWidth (260).toFloat().withSizeKeepingCentre (260.0f, 34.0f));

    // Separadores
    g.setColour (Palette::panelLine);
    g.drawHorizontalLine (headerArea.getBottom(), (float) headerArea.getX(), (float) headerArea.getRight());
    g.drawVerticalLine (sidebarArea.getRight(), (float) sidebarArea.getY(), (float) bottomArea.getBottom());
    g.drawHorizontalLine (bottomArea.getY(), (float) sidebarArea.getRight(), (float) bottomArea.getRight());

    // Separadores entre perillas del panel izquierdo
    g.setColour (Palette::panelLine.withAlpha (0.6f));
    for (auto* k : { &retune, &tolerance })
        g.drawHorizontalLine (k->getBottom() + 4, (float) sidebarArea.getX() + 30.0f, (float) sidebarArea.getRight() - 30.0f);


}

void AfinadorEditor::paintOverChildren (Graphics& g)
{
    // El aviso de estado debe quedar por encima de la vista
    if (statusText.isNotEmpty())
    {
        g.setFont (Font (FontOptions (14.0f)));
        const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), statusText) + 30.0f;
        auto box = Rectangle<float> (w, 32.0f).withCentre ({ (float) mainArea.getCentreX(), (float) mainArea.getY() + 58.0f });
        g.setColour (Palette::raised);
        g.fillRoundedRectangle (box, 8.0f);
        g.setColour (Palette::accentDim);
        g.drawRoundedRectangle (box, 8.0f, 1.0f);
        g.setColour (Palette::text);
        g.drawText (statusText, box, Justification::centred);
    }
}

void AfinadorEditor::resized()
{
    processor.uiWidth = getWidth();
    processor.uiHeight = getHeight();

    auto r = getLocalBounds().reduced (8);
    headerArea = r.removeFromTop (78);
    bottomArea = r.removeFromBottom (66);
    sidebarArea = r.removeFromLeft (210);
    mainArea = r;
    bottomArea = bottomArea.withTrimmedLeft (sidebarArea.getWidth());
    sidebarArea = sidebarArea.withBottom (bottomArea.getBottom());

    // Encabezado
    auto h = headerArea.reduced (24, 16);
    tabs.setBounds (Rectangle<int> (jmin (400, getWidth() / 3), 46).withCentre (headerArea.getCentre()));
    settingsButton.setBounds (h.removeFromRight (44));
    h.removeFromRight (12);
    presetBox.setBounds (h.removeFromRight (200));
    h.removeFromRight (16);
    redoButton.setBounds (h.removeFromRight (40));
    h.removeFromRight (6);
    undoButton.setBounds (h.removeFromRight (40));

    // Panel izquierdo
    auto s = sidebarArea.reduced (22, 18);
    const int knobH = jlimit (130, 175, (s.getHeight() - 170) / 3);
    retune.setBounds (s.removeFromTop (knobH));
    s.removeFromTop (10);
    tolerance.setBounds (s.removeFromTop (knobH));
    s.removeFromTop (10);
    humanize.setBounds (s.removeFromTop (knobH));
    s.removeFromTop (8);
    keyLabel.setBounds (s.removeFromTop (22));
    keyBox.setBounds (s.removeFromTop (38));
    s.removeFromTop (12);
    scaleLabel.setBounds (s.removeFromTop (22));
    scaleBox.setBounds (s.removeFromTop (38));

    // Páginas
    graph.setBounds (mainArea);
    advanced.setBounds (mainArea);
    auto autoArea = mainArea;
    auto rightCol = autoArea.removeFromRight (200).reduced (24, 30);
    tuneDisplay.setBounds (autoArea.reduced (10));
    autoVibrato.setBounds (rightCol.removeFromTop (rightCol.getHeight() / 2).withSizeKeepingCentre (150, 170));
    autoFormant.setBounds (rightCol.withSizeKeepingCentre (150, 170));

    // Barra inferior
    auto b = bottomArea.reduced (24, 13);
    correctionButton.setBounds (b.removeFromLeft (130));
    b.removeFromLeft (10);
    detectKeyButton.setBounds (b.removeFromLeft (170));
    b.removeFromLeft (10);
    resetNotesButton.setBounds (b.removeFromLeft (160));
    b.removeFromLeft (30);
    outputSlider.setBounds (b.removeFromRight (190));
    outputIcon.setBounds (b.removeFromRight (40));
    b.removeFromRight (30);
    mixLabel.setBounds (b.removeFromLeft (60));
    mixSlider.setBounds (b.withWidth (jmin (b.getWidth(), 320)));
}
