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

    void drawSectionTitle (Graphics& g, const String& text, Rectangle<int> area)
    {
        g.setColour (Palette::textDim);
        g.setFont (Font (FontOptions (13.0f)).withExtraKerningFactor (0.12f));
        g.drawText (text, area, Justification::centredLeft);
    }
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
    g.drawText ("AFINACION", r.withSizeKeepingCentre (radius, radius * 0.2f).translated (0, radius * 0.62f), Justification::centred);
}

// ================= LabeledKnob =================

LabeledKnob::LabeledKnob (const String& t) : title (t)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 90, 22);
    addAndMakeVisible (slider);
}

void LabeledKnob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedTop (24));
}

void LabeledKnob::paint (Graphics& g)
{
    g.setColour (Palette::textDim);
    g.setFont (Font (FontOptions (13.0f)).withExtraKerningFactor (0.12f));
    g.drawText (title, getLocalBounds().removeFromTop (22), Justification::centred);
}

// ================= Editor =================

AfinadorEditor::AfinadorEditor (AfinadorProcessor& p)
    : AudioProcessorEditor (&p), processor (p), display (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (display);

    keyBox.addItemList ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    scaleBox.addItemList ({ "Cromatica", "Mayor", "Menor" }, 1);
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);
    keyAtt = std::make_unique<ComboAttachment> (p.params, ParamIDs::key, keyBox);
    scaleAtt = std::make_unique<ComboAttachment> (p.params, ParamIDs::scale, scaleBox);

    auto attach = [&] (LabeledKnob& k, const char* id)
    {
        addAndMakeVisible (k);
        sliderAtts.push_back (std::make_unique<SliderAttachment> (p.params, id, k.slider));
    };
    attach (retune, ParamIDs::retune);
    attach (humanize, ParamIDs::humanize);
    attach (vibrato, ParamIDs::vibrato);
    attach (tolerance, ParamIDs::tolerance);
    attach (formant, ParamIDs::formant);
    attach (mix, ParamIDs::mix);

    retune.slider.textFromValueFunction = [] (double v) { return String (v, v < 10.0 ? 1 : 0) + " ms"; };
    humanize.slider.textFromValueFunction = [] (double v) { return String ((int) std::round (v)) + " %"; };
    vibrato.slider.textFromValueFunction = [] (double v) { return String ((int) std::round (v)) + " %"; };
    tolerance.slider.textFromValueFunction = [] (double v) { return "+/- " + String ((int) std::round (v)) + " ct"; };
    formant.slider.textFromValueFunction = [] (double v) { return String (v, 1) + " st"; };
    mix.slider.textFromValueFunction = [] (double v) { return String ((int) std::round (v)) + " %"; };
    for (auto* k : { &retune, &humanize, &vibrato, &tolerance, &formant, &mix })
        k->slider.updateText();

    setSize (980, 640);
}

AfinadorEditor::~AfinadorEditor()
{
    setLookAndFeel (nullptr);
}

void AfinadorEditor::paint (Graphics& g)
{
    g.fillAll (Palette::background);
    auto r = getLocalBounds().reduced (12);

    g.setColour (Palette::panel);
    g.fillRoundedRectangle (r.toFloat(), 14.0f);
    g.setColour (Palette::panelLine);
    g.drawRoundedRectangle (r.toFloat(), 14.0f, 1.0f);

    // Encabezado: logo de barras + nombre
    auto header = r.removeFromTop (64).reduced (24, 0);
    {
        const float heights[] = { 0.35f, 0.7f, 1.0f, 0.6f, 0.3f };
        const float bx = (float) header.getX(), cy = (float) header.getCentreY();
        g.setColour (Palette::text);
        for (int i = 0; i < 5; ++i)
            g.fillRoundedRectangle (bx + (float) i * 6.0f, cy - 13.0f * heights[i], 3.0f, 26.0f * heights[i], 1.5f);
        g.setFont (Font (FontOptions (20.0f)).withExtraKerningFactor (0.35f));
        g.drawText ("AFINADOR", header.withTrimmedLeft (50), Justification::centredLeft);

        g.setFont (Font (FontOptions (12.0f)));
        g.setColour (processor.isDetectorReady() ? Palette::textDim : Colour (0xffe0a060));
        g.drawText (processor.isDetectorReady() ? "Detector SwiftF0 activo" : "Detector de respaldo (YIN)",
                    header, Justification::centredRight);
    }
    g.setColour (Palette::panelLine);
    g.drawHorizontalLine (r.getY(), (float) r.getX(), (float) r.getRight());

    // Secciones
    auto bottom = getLocalBounds().reduced (12).removeFromBottom (170);
    g.drawHorizontalLine (bottom.getY(), (float) bottom.getX(), (float) bottom.getRight());

    drawSectionTitle (g, "TONALIDAD", { 40, 96, 160, 20 });
    drawSectionTitle (g, "ESCALA", { 40, 176, 160, 20 });
}

void AfinadorEditor::resized()
{
    auto r = getLocalBounds().reduced (12);
    r.removeFromTop (64);
    auto bottom = r.removeFromBottom (170).reduced (24, 16);

    auto left = r.removeFromLeft (210).reduced (28, 16);
    auto right = r.removeFromRight (210).reduced (28, 16);
    display.setBounds (r.reduced (8, 12));

    keyBox.setBounds (40, 120, 150, 36);
    scaleBox.setBounds (40, 200, 150, 36);
    retune.setBounds (left.withTrimmedTop (190).withHeight (150));

    humanize.setBounds (right.removeFromTop (175));
    vibrato.setBounds (right.removeFromTop (175));

    const int w = bottom.getWidth() / 3;
    tolerance.setBounds (bottom.removeFromLeft (w).withSizeKeepingCentre (140, 138));
    formant.setBounds (bottom.removeFromLeft (w).withSizeKeepingCentre (140, 138));
    mix.setBounds (bottom.withSizeKeepingCentre (140, 138));
}
