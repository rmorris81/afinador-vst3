#include "GraphView.h"

using namespace juce;

namespace
{
    const char* kNoteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const char* kSolfege[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };

    constexpr int kMinNoteFrames = 4;     // 64 ms
    constexpr int kSwitchFrames = 4;      // cuadros seguidos fuera de la nota para cambiar de nota
    constexpr int kGapFrames = 4;         // silencio que corta una frase

    String formatTime (double seconds)
    {
        seconds = jmax (0.0, seconds);
        const int m = (int) (seconds / 60.0);
        const double s = seconds - 60.0 * m;
        return String (m) + ":" + String (s, 3).paddedLeft ('0', 6);
    }

    // Acción de deshacer para las ediciones de notas
    struct NoteEditAction : public UndoableAction
    {
        NoteEditAction (AfinadorProcessor& p, std::vector<NoteEdit> b, std::vector<NoteEdit> a)
            : proc (p), before (std::move (b)), after (std::move (a)) {}
        bool perform() override { proc.setNoteEdits (after); return true; }
        bool undo() override { proc.setNoteEdits (before); return true; }
        int getSizeInUnits() override { return 10 + (int) (before.size() + after.size()); }

        AfinadorProcessor& proc;
        std::vector<NoteEdit> before, after;
    };
}

String GraphView::keyDisplayName (int key)
{
    key = ((key % 12) + 12) % 12;
    return String (kSolfege[key]) + " (" + kNoteNames[key] + ")";
}

String GraphView::noteName (int midi)
{
    return String (kNoteNames[((midi % 12) + 12) % 12]) + String (midi / 12 - 1);
}

GraphView::GraphView (AfinadorProcessor& p) : processor (p)
{
    for (auto* b : { &toStartButton, &captureButton, &followButton, &zoomOutButton, &zoomInButton, &zoomFitButton })
    {
        b->framed = true;
        addAndMakeVisible (b);
    }
    captureButton.setClickingTogglesState (true);
    captureButton.setToggleState (processor.captureEnabled.load(), dontSendNotification);
    captureButton.onClick = [this] { processor.captureEnabled.store (captureButton.getToggleState()); repaint(); };

    followButton.setClickingTogglesState (true);
    followButton.setToggleState (true, dontSendNotification);

    toStartButton.onClick = [this]
    {
        for (const auto& n : notes) { scrollToFrame (n.start - viewLen * 0.05); return; }
        scrollToFrame (0.0);
    };
    zoomInButton.onClick = [this] { setViewLength (viewLen * 0.6, viewStart + viewLen * 0.5, 0.5f); };
    zoomOutButton.onClick = [this] { setViewLength (viewLen / 0.6, viewStart + viewLen * 0.5, 0.5f); };
    zoomFitButton.onClick = [this] { zoomToFit(); };

    snapButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("C" "\xc3\xb3" "mo se ajustan las notas al arrastrarlas")));
    snapButton.onClick = [this]
    {
        snap = snap == Snap::scale ? Snap::semitone : snap == Snap::semitone ? Snap::free : Snap::scale;
        updateSnapButton();
    };
    updateSnapButton();
    addAndMakeVisible (snapButton);

    setTooltip (juce::String (juce::CharPointer_UTF8 ("Arrastra una nota hacia arriba o abajo para cambiarla. Doble clic la devuelve a autom" "\xc3\xa1" "tico. "))
                + juce::String (juce::CharPointer_UTF8 ("Clic derecho para m" "\xc3\xa1" "s opciones.")));
    startTimerHz (30);
}

GraphView::~GraphView() = default;

void GraphView::updateSnapButton()
{
    snapButton.setButtonText (snap == Snap::scale ? juce::String (juce::CharPointer_UTF8 ("Im" "\xc3\xa1" "n: escala")) : snap == Snap::semitone ? juce::String (juce::CharPointer_UTF8 ("Im" "\xc3\xa1" "n: semitono")) : juce::String (juce::CharPointer_UTF8 ("Im" "\xc3\xa1" "n: libre")));
}

// ================= Datos =================

void GraphView::timerCallback()
{
    const auto version = processor.timeline.version.load (std::memory_order_acquire);
    const int key = (int) processor.params.getRawParameterValue (ParamIDs::key)->load();
    const int scale = (int) processor.params.getRawParameterValue (ParamIDs::scale)->load();
    const auto now = Time::getMillisecondCounterHiRes();
    const bool settingsChanged = key != builtKey || scale != builtScale || processor.getNoteEdits().size() != builtEdits;
    if (drag != Drag::notes && (settingsChanged || (version != builtVersion && now - lastRebuildMs > 200.0)))
        rebuildNotes();

    if (captureButton.getToggleState() != processor.captureEnabled.load())
        captureButton.setToggleState (processor.captureEnabled.load(), dontSendNotification);

    // Seguir la reproducción
    if (followButton.getToggleState() && processor.hostPlaying.load() && drag == Drag::none && isShowing())
    {
        const double ph = processor.hostSeconds.load() / Timeline::kFrameSeconds;
        if (ph < viewStart || ph > viewStart + viewLen * 0.92)
            scrollToFrame (ph - viewLen * 0.1);
    }
    if (isShowing())
        repaint();
}

void GraphView::rebuildNotes()
{
    auto& tl = processor.timeline;
    builtVersion = tl.version.load();
    builtKey = (int) processor.params.getRawParameterValue (ParamIDs::key)->load();
    builtScale = (int) processor.params.getRawParameterValue (ParamIDs::scale)->load();
    builtEdits = processor.getNoteEdits().size();
    lastRebuildMs = Time::getMillisecondCounterHiRes();
    captureLength = tl.length.load();

    std::vector<DetectedNote> result;
    auto finish = [&] (int start, int end)
    {
        if (end - start < kMinNoteFrames) return;
        double sum = 0.0; int count = 0;
        for (int i = start; i < end; ++i)
        {
            const float d = tl.detected[i].load (std::memory_order_relaxed);
            if (d > 0.0f) { sum += d; ++count; }
        }
        if (count < kMinNoteFrames) return;
        DetectedNote n;
        n.start = start; n.end = end;
        n.meanPitch = (float) (sum / count);
        n.note = Corrector::nearestNote (n.meanPitch, builtKey, builtScale);
        n.target = (float) n.note;
        result.push_back (n);
    };

    // Tono suavizado (mediana de 5 cuadros con voz) para que el vibrato no parta las notas
    auto smoothAt = [&] (int i)
    {
        float v[5]; int c = 0;
        for (int k = i - 2; k <= i + 2; ++k)
            if (k >= 0 && k < captureLength)
            {
                const float d = tl.detected[k].load (std::memory_order_relaxed);
                if (d > 0.0f) v[c++] = d;
            }
        std::sort (v, v + c);
        return c > 0 ? v[c / 2] : 0.0f;
    };

    int segStart = -1, current = 0, lastVoiced = -100, streak = 0, streakStart = 0;
    for (int i = 0; i < captureLength; ++i)
    {
        const float raw = tl.detected[i].load (std::memory_order_relaxed);
        if (raw <= 0.0f)
        {
            if (segStart >= 0 && i - lastVoiced > kGapFrames)
            {
                finish (segStart, lastVoiced + 1);
                segStart = -1;
            }
            continue;
        }
        const float d = smoothAt (i);
        if (segStart < 0)
        {
            segStart = i;
            current = Corrector::nearestNote (d, builtKey, builtScale);
            streak = 0;
        }
        else if (std::abs (d - (float) current) > 0.75f)
        {
            if (streak == 0) streakStart = i;
            if (++streak >= kSwitchFrames)
            {
                finish (segStart, streakStart);
                segStart = streakStart;
                current = Corrector::nearestNote (d, builtKey, builtScale);
                streak = 0;
            }
        }
        else
        {
            streak = 0;
        }
        lastVoiced = i;
    }
    if (segStart >= 0)
        finish (segStart, lastVoiced + 1);

    // Unir notas vecinas iguales separadas por un hueco corto
    std::vector<DetectedNote> merged;
    for (const auto& n : result)
    {
        if (! merged.empty() && merged.back().note == n.note && n.start - merged.back().end <= 2 * kGapFrames)
        {
            auto& m = merged.back();
            const float wa = (float) (m.end - m.start), wb = (float) (n.end - n.start);
            m.meanPitch = (m.meanPitch * wa + n.meanPitch * wb) / (wa + wb);
            m.end = n.end;
        }
        else
        {
            merged.push_back (n);
        }
    }
    result = std::move (merged);

    // Aplicar las ediciones del usuario (por superposición)
    for (const auto& e : processor.getNoteEdits())
    {
        for (auto& n : result)
        {
            const int overlap = jmin (n.end, e.end) - jmax (n.start, e.start);
            if (overlap > (n.end - n.start) / 2)
            {
                n.target = e.midi;
                n.edited = true;
            }
        }
    }

    // Conservar la selección por posición
    std::vector<int> newSel;
    for (int idx : selection)
        if (idx >= 0 && idx < (int) notes.size())
            for (int k = 0; k < (int) result.size(); ++k)
                if (result[(size_t) k].start == notes[(size_t) idx].start)
                    newSel.push_back (k);
    selection = newSel;
    if (hoverNote >= (int) result.size()) hoverNote = -1;

    notes = std::move (result);

    if (! userMovedPitch)
        fitPitchRange();
    if (! didInitialFit && ! notes.empty())
    {
        didInitialFit = true;
        if (! processor.hostPlaying.load())
            zoomToFit();
    }
}

void GraphView::fitPitchRange()
{
    if (notes.empty())
    {
        pitchLo = 52.0f; pitchHi = 76.0f;
        return;
    }
    float lo = 200.0f, hi = 0.0f;
    for (const auto& n : notes)
    {
        lo = jmin (lo, n.target, n.meanPitch);
        hi = jmax (hi, n.target, n.meanPitch);
    }
    lo -= 3.0f; hi += 3.0f;
    const float span = jmax (15.0f, hi - lo);
    const float mid = (lo + hi) * 0.5f;
    pitchLo = std::floor (mid - span * 0.5f);
    pitchHi = std::ceil (mid + span * 0.5f);
}

void GraphView::zoomToFit()
{
    userMovedPitch = false;
    fitPitchRange();
    if (notes.empty())
    {
        viewStart = 0.0;
        viewLen = 10.0 / Timeline::kFrameSeconds;
    }
    else
    {
        const double a = notes.front().start, b = notes.back().end;
        const double pad = jmax (20.0, (b - a) * 0.04);
        viewStart = jmax (0.0, a - pad);
        viewLen = jmax (100.0, b - a + 2.0 * pad);
    }
    repaint();
}

void GraphView::scrollToFrame (double frame)
{
    viewStart = jmax (0.0, frame);
    repaint();
}

void GraphView::setViewLength (double len, double anchorFrame, float anchorRatio)
{
    len = jlimit (60.0, (double) Timeline::kMaxFrames, len);
    viewLen = len;
    viewStart = jmax (0.0, anchorFrame - len * anchorRatio);
    repaint();
}

// ================= Geometría =================

float GraphView::xForFrame (double frame) const
{
    return (float) rollArea.getX() + (float) ((frame - viewStart) / viewLen) * (float) rollArea.getWidth();
}

double GraphView::frameForX (float x) const
{
    return viewStart + (double) (x - (float) rollArea.getX()) / (double) rollArea.getWidth() * viewLen;
}

float GraphView::yForMidi (float midi) const
{
    return (float) rollArea.getY() + (pitchHi + 0.5f - midi) / (pitchHi - pitchLo + 1.0f) * (float) rollArea.getHeight();
}

float GraphView::midiForY (float y) const
{
    return pitchHi + 0.5f - (y - (float) rollArea.getY()) / (float) rollArea.getHeight() * (pitchHi - pitchLo + 1.0f);
}

float GraphView::rowHeight() const
{
    return (float) rollArea.getHeight() / (pitchHi - pitchLo + 1.0f);
}

Rectangle<float> GraphView::noteRect (const DetectedNote& n) const
{
    const float h = jlimit (8.0f, 30.0f, rowHeight() * 0.82f);
    const float x0 = xForFrame (n.start), x1 = xForFrame (n.end);
    return { x0, yForMidi (n.target) - h * 0.5f, jmax (3.0f, x1 - x0), h };
}

int GraphView::noteAt (juce::Point<float> p) const
{
    for (int i = (int) notes.size() - 1; i >= 0; --i)
    {
        const auto& n = notes[(size_t) i];
        DetectedNote shown = n;
        if (drag == Drag::notes && i < (int) dragPreview.size() && dragPreview[(size_t) i] > 0.0f)
            shown.target = dragPreview[(size_t) i];
        if (noteRect (shown).expanded (0.0f, 3.0f).contains (p))
            return i;
    }
    return -1;
}

void GraphView::resized()
{
    auto r = getLocalBounds();
    transportArea = r.removeFromBottom (64);
    lyricsArea = r.removeFromBottom (28);
    rulerArea = r.removeFromTop (34);
    keysArea = r.removeFromLeft (52);
    rollArea = r;
    rulerArea = rulerArea.withTrimmedLeft (52);
    lyricsArea = lyricsArea.withTrimmedLeft (0);

    auto t = transportArea.reduced (14, 12);
    toStartButton.setBounds (t.removeFromLeft (40));
    t.removeFromLeft (6);
    captureButton.setBounds (t.removeFromLeft (40));
    t.removeFromLeft (6);
    followButton.setBounds (t.removeFromLeft (40));
    t.removeFromLeft (10);
    timeArea = t.removeFromLeft (190);
    t.removeFromLeft (10);
    zoomFitButton.setBounds (t.removeFromRight (40));
    t.removeFromRight (6);
    zoomInButton.setBounds (t.removeFromRight (40));
    t.removeFromRight (6);
    zoomOutButton.setBounds (t.removeFromRight (40));
    t.removeFromRight (10);
    snapButton.setBounds (t.removeFromRight (140));
    t.removeFromRight (10);
    overviewArea = t;
}

// ================= Dibujo =================

void GraphView::paint (Graphics& g)
{
    g.setColour (Palette::background.brighter (0.02f));
    g.fillRect (getLocalBounds());

    drawRoll (g);
    drawRuler (g);
    drawKeys (g);
    drawLyricsLane (g);
    drawTransport (g);
}

void GraphView::drawRuler (Graphics& g)
{
    g.setColour (Palette::background.brighter (0.02f));
    g.fillRect (rulerArea);
    g.setColour (Palette::panelLine);
    g.drawHorizontalLine (rulerArea.getBottom() - 1, (float) keysArea.getX(), (float) rulerArea.getRight());

    const double bpm = jlimit (20.0, 400.0, processor.hostBpm.load());
    const int num = processor.hostSigNum.load(), den = processor.hostSigDen.load();
    const double beatFrames = (60.0 / bpm) * (4.0 / den) / Timeline::kFrameSeconds;
    const double pxPerBeat = (double) rollArea.getWidth() * beatFrames / viewLen;
    const double barFrames = beatFrames * num;
    const double pxPerBar = pxPerBeat * num;
    int barStep = 1;
    while (pxPerBar * barStep < 70.0) barStep *= 2;
    const bool showBeats = pxPerBeat >= 60.0;

    g.setFont (Font (FontOptions (13.0f)));
    const int firstBeat = (int) std::floor (viewStart / beatFrames);
    const int lastBeat = (int) std::ceil ((viewStart + viewLen) / beatFrames);
    for (int b = jmax (0, firstBeat); b <= lastBeat; ++b)
    {
        const int bar = b / num, beat = b % num;
        if (beat != 0 && ! showBeats) continue;
        if (beat == 0 && bar % barStep != 0) continue;
        const float x = xForFrame (b * beatFrames);
        if (x < (float) rulerArea.getX() || x > (float) rulerArea.getRight()) continue;
        g.setColour (beat == 0 ? Palette::textDim : Palette::textDim.withAlpha (0.6f));
        g.drawText (String (bar + 1) + "." + String (beat + 1), Rectangle<float> (x + 4.0f, (float) rulerArea.getY(), 60.0f, (float) rulerArea.getHeight()),
                    Justification::centredLeft);
        g.drawVerticalLine ((int) x, (float) rulerArea.getBottom() - (beat == 0 ? 10.0f : 5.0f), (float) rulerArea.getBottom());
    }
    ignoreUnused (barFrames);
}

void GraphView::drawKeys (Graphics& g)
{
    g.setColour (Palette::background.brighter (0.02f));
    g.fillRect (keysArea);
    const float rh = rowHeight();
    g.setFont (Font (FontOptions (jlimit (10.0f, 15.0f, rh * 0.8f))));
    for (int m = (int) pitchLo; m <= (int) pitchHi; ++m)
    {
        const bool inScale = Corrector::inScale (m, builtKey < 0 ? 0 : builtKey, builtScale < 0 ? 0 : builtScale);
        const bool isC = (m % 12) == 0;
        if (rh < 13.0f && ! isC && ! (inScale && rh >= 9.0f)) continue;
        if (! inScale && rh < 16.0f) continue;
        const float y = yForMidi ((float) m);
        g.setColour (inScale ? Palette::text.withAlpha (isC ? 0.95f : 0.75f) : Palette::textDim.withAlpha (0.5f));
        g.drawText (noteName (m), Rectangle<float> ((float) keysArea.getX() + 6.0f, y - rh * 0.5f, (float) keysArea.getWidth() - 10.0f, rh),
                    Justification::centredLeft);
    }
    g.setColour (Palette::panelLine);
    g.drawVerticalLine (keysArea.getRight() - 1, (float) rulerArea.getY(), (float) keysArea.getBottom());
}

void GraphView::drawRoll (Graphics& g)
{
    const auto area = rollArea.toFloat();
    Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (rollArea);

    ColourGradient bg (Colour (0xff0d1017), area.getCentreX(), area.getY(), Colour (0xff090b10), area.getCentreX(), area.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRect (area);

    // Filas de semitono: las notas fuera de la escala, más oscuras
    const float rh = rowHeight();
    const int key = builtKey < 0 ? 0 : builtKey, scale = builtScale < 0 ? 0 : builtScale;
    for (int m = (int) pitchLo; m <= (int) pitchHi; ++m)
    {
        const float y = yForMidi ((float) m);
        if (! Corrector::inScale (m, key, scale))
        {
            g.setColour (Colours::black.withAlpha (0.22f));
            g.fillRect (area.getX(), y - rh * 0.5f, area.getWidth(), rh);
        }
        g.setColour ((m % 12) == 0 ? Palette::panelLine.withAlpha (0.9f) : Palette::grid);
        g.drawHorizontalLine ((int) (y + rh * 0.5f), area.getX(), area.getRight());
    }

    // Líneas de compás
    {
        const double bpm = jlimit (20.0, 400.0, processor.hostBpm.load());
        const int num = processor.hostSigNum.load(), den = processor.hostSigDen.load();
        const double beatFrames = (60.0 / bpm) * (4.0 / den) / Timeline::kFrameSeconds;
        const double pxPerBeat = area.getWidth() * beatFrames / viewLen;
        const int first = (int) std::floor (viewStart / beatFrames), last = (int) std::ceil ((viewStart + viewLen) / beatFrames);
        if (pxPerBeat > 6.0)
            for (int b = jmax (0, first); b <= last; ++b)
            {
                const bool bar = b % num == 0;
                if (! bar && pxPerBeat < 25.0) continue;
                g.setColour (bar ? Palette::panelLine.withAlpha (0.8f) : Palette::grid);
                g.drawVerticalLine ((int) xForFrame (b * beatFrames), area.getY(), area.getBottom());
            }
    }

    auto& tl = processor.timeline;
    const int len = captureLength;
    const int f0 = jmax (0, (int) std::floor (viewStart)), f1 = jmin (len, (int) std::ceil (viewStart + viewLen) + 1);
    const float pxPerFrame = area.getWidth() / (float) viewLen;
    const int step = jmax (1, (int) (1.0f / jmax (0.001f, pxPerFrame)));

    // Forma de onda de fondo
    if (f1 > f0)
    {
        float maxLevel = 1.0e-4f;
        for (int i = 0; i < len; i += 4) maxLevel = jmax (maxLevel, tl.level[i].load (std::memory_order_relaxed));
        const float base = area.getY() + area.getHeight() * 0.70f;
        const float amp = area.getHeight() * 0.24f;
        Path wave;
        wave.startNewSubPath (xForFrame (f0), base);
        for (int i = f0; i < f1; i += step)
        {
            float lv = 0.0f;
            for (int k = i; k < jmin (f1, i + step); ++k) lv = jmax (lv, tl.level[k].load (std::memory_order_relaxed));
            wave.lineTo (xForFrame (i), base - amp * std::sqrt (lv / maxLevel));
        }
        for (int i = ((f1 - 1 - f0) / step) * step + f0; i >= f0; i -= step)
        {
            float lv = 0.0f;
            for (int k = i; k < jmin (f1, i + step); ++k) lv = jmax (lv, tl.level[k].load (std::memory_order_relaxed));
            wave.lineTo (xForFrame (i), base + amp * 0.6f * std::sqrt (lv / maxLevel));
        }
        wave.closeSubPath();
        ColourGradient wg (Palette::accentDim.withAlpha (0.22f), 0.0f, base - amp, Palette::accentDim.withAlpha (0.03f), 0.0f, base + amp * 0.6f, false);
        g.setGradientFill (wg);
        g.fillPath (wave);
    }

    // Notas
    const auto selected = [this] (int i) { return std::find (selection.begin(), selection.end(), i) != selection.end(); };
    for (int i = 0; i < (int) notes.size(); ++i)
    {
        DetectedNote n = notes[(size_t) i];
        if (n.end < viewStart || n.start > viewStart + viewLen) continue;
        if (drag == Drag::notes && i < (int) dragPreview.size() && dragPreview[(size_t) i] > 0.0f)
            n.target = dragPreview[(size_t) i];
        const bool sel = selected (i), hov = i == hoverNote;
        const bool moved = std::abs (n.target - (float) n.note) > 0.001f;
        const auto r = noteRect (n);

        // Posición original, si se movió
        if (moved)
        {
            DetectedNote orig = n; orig.target = (float) n.note;
            const auto o = noteRect (orig);
            Path dash; dash.addRoundedRectangle (o, o.getHeight() * 0.3f);
            Path dashed;
            const float dashes[] = { 4.0f, 4.0f };
            PathStrokeType (1.0f).createDashedStroke (dashed, dash, dashes, 2);
            g.setColour (Palette::textDim.withAlpha (0.45f));
            g.fillPath (dashed);
        }

        // Brillo
        g.setColour (Palette::accent.withAlpha (sel ? 0.16f : 0.07f));
        g.fillRoundedRectangle (r.expanded (4.0f, 4.0f), r.getHeight() * 0.45f);

        ColourGradient fill (Colour (0xffb9c6dc).withAlpha (sel ? 0.78f : 0.55f), r.getX(), r.getY(),
                             Colour (0xff6c7b96).withAlpha (sel ? 0.7f : 0.45f), r.getX(), r.getBottom(), false);
        if (n.edited || moved)
        {
            fill = ColourGradient (Colour (0xffc9dbff).withAlpha (sel ? 0.85f : 0.65f), r.getX(), r.getY(),
                                   Colour (0xff5d7bb3).withAlpha (0.6f), r.getX(), r.getBottom(), false);
        }
        g.setGradientFill (fill);
        g.fillRoundedRectangle (r, r.getHeight() * 0.3f);
        g.setColour (sel || hov ? Palette::text : Palette::accent.withAlpha (0.55f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.3f, sel ? 1.8f : 1.0f);
    }

    // Curvas: tono cantado (tenue) y tono resultante (brillante)
    if (f1 > f0)
    {
        Path sung, result;
        bool sOpen = false, rOpen = false;
        size_t ni = 0;
        for (int i = f0; i < f1; ++i)
        {
            const float d = tl.detected[i].load (std::memory_order_relaxed);
            if (d <= 0.0f) { sOpen = rOpen = false; continue; }
            const float x = xForFrame (i);
            if (! sOpen) { sung.startNewSubPath (x, yForMidi (d)); sOpen = true; }
            else sung.lineTo (x, yForMidi (d));

            // Nota que contiene este cuadro: si fue editada se muestra una vista previa
            while (ni < notes.size() && notes[ni].end <= i) ++ni;
            float out = tl.corrected[i].load (std::memory_order_relaxed);
            if (ni < notes.size() && notes[ni].start <= i)
            {
                const auto& n = notes[ni];
                float tgt = n.target;
                if (drag == Drag::notes && ni < dragPreview.size() && dragPreview[ni] > 0.0f)
                    tgt = dragPreview[ni];
                if (n.edited || std::abs (tgt - (float) n.note) > 0.001f)
                    out = tgt + (d - n.meanPitch) * 0.35f;
            }
            if (out <= 0.0f) { rOpen = false; continue; }
            if (! rOpen) { result.startNewSubPath (x, yForMidi (out)); rOpen = true; }
            else result.lineTo (x, yForMidi (out));
        }
        g.setColour (Palette::textDim.withAlpha (0.55f));
        g.strokePath (sung, PathStrokeType (1.0f));
        g.setColour (Colours::white.withAlpha (0.12f));
        g.strokePath (result, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Colours::white.withAlpha (0.92f));
        g.strokePath (result, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // Etiqueta de la nota bajo el mouse o seleccionada
    const int labelNote = hoverNote >= 0 ? hoverNote : (selection.size() == 1 ? selection.front() : -1);
    if (labelNote >= 0 && labelNote < (int) notes.size())
    {
        DetectedNote n = notes[(size_t) labelNote];
        if (drag == Drag::notes && labelNote < (int) dragPreview.size() && dragPreview[(size_t) labelNote] > 0.0f)
            n.target = dragPreview[(size_t) labelNote];
        const auto r = noteRect (n);
        const int whole = (int) std::lround (n.target);
        const int targetCents = (int) std::lround ((n.target - (float) whole) * 100.0f);
        const int sungCents = (int) std::lround ((n.meanPitch - n.target) * 100.0f);
        String text = noteName (whole);
        if (targetCents != 0) text << (targetCents > 0 ? " +" : " ") << targetCents << " ct";
        text << "   cantado: " << (sungCents >= 0 ? "+" : "") << sungCents << " ct";
        g.setFont (Font (FontOptions (13.0f)));
        const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 16.0f;
        auto box = Rectangle<float> (r.getX(), r.getY() - 26.0f, w, 20.0f);
        if (box.getY() < area.getY()) box.setY (r.getBottom() + 6.0f);
        box.setX (jlimit (area.getX() + 2.0f, area.getRight() - w - 2.0f, box.getX()));
        g.setColour (Palette::raised.withAlpha (0.95f));
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (Palette::text);
        g.drawText (text, box, Justification::centred);
    }

    // Línea de reproducción
    const double ph = processor.hostSeconds.load() / Timeline::kFrameSeconds;
    const float phx = xForFrame (ph);
    if (phx >= area.getX() && phx <= area.getRight())
    {
        g.setColour (Colours::white.withAlpha (0.15f));
        g.fillRect (phx - 2.0f, area.getY(), 5.0f, area.getHeight());
        g.setColour (Colours::white.withAlpha (0.9f));
        g.fillRect (phx - 0.75f, area.getY(), 1.5f, area.getHeight());
    }

    // Sin captura todavía
    if (notes.empty())
    {
        auto msg = area.withSizeKeepingCentre (jmin (560.0f, area.getWidth() - 40.0f), 110.0f);
        g.setColour (Palette::panel.withAlpha (0.92f));
        g.fillRoundedRectangle (msg, 12.0f);
        g.setColour (Palette::panelLine);
        g.drawRoundedRectangle (msg, 12.0f, 1.0f);
        g.setColour (Palette::text);
        g.setFont (Font (FontOptions (17.0f)));
        g.drawText (processor.captureEnabled.load() ? juce::String (juce::CharPointer_UTF8 ("Reproduce la canci" "\xc3\xb3" "n en Cubase")) : juce::String (juce::CharPointer_UTF8 ("La captura est" "\xc3\xa1" " en pausa")),
                    msg.removeFromTop (52.0f).withTrimmedTop (14.0f), Justification::centred);
        g.setColour (Palette::textDim);
        g.setFont (Font (FontOptions (14.0f)));
        g.drawFittedText (processor.captureEnabled.load()
                              ? juce::String (juce::CharPointer_UTF8 ("Afinador ir" "\xc3\xa1" " dibujando aqu" "\xc3\xad" " las notas de la voz. Despu" "\xc3\xa9" "s podr" "\xc3\xa1" "s arrastrarlas\na otra altura y el cambio se escucha en la siguiente pasada."))
                              : juce::String (juce::CharPointer_UTF8 ("Activa el bot" "\xc3\xb3" "n de captura (c" "\xc3\xad" "rculo) para que Afinador dibuje las notas.")),
                          msg.reduced (20, 4).toNearestInt(), Justification::centredTop, 2);
    }
}

void GraphView::drawLyricsLane (Graphics& g)
{
    g.setColour (Palette::background.brighter (0.03f));
    g.fillRect (lyricsArea);
    g.setColour (Palette::panelLine);
    g.drawHorizontalLine (lyricsArea.getY(), (float) lyricsArea.getX(), (float) lyricsArea.getRight());
    g.setFont (Font (FontOptions (12.0f)).withExtraKerningFactor (0.1f));
    g.setColour (Palette::textDim);
    g.drawText ("LETRA", lyricsArea.withWidth (keysArea.getWidth()).withTrimmedLeft (6), Justification::centredLeft);
    g.setColour (Palette::textDim.withAlpha (0.5f));
    g.setFont (Font (FontOptions (13.0f)));
    g.drawText (juce::String (juce::CharPointer_UTF8 ("Aqu" "\xc3\xad" " aparecer" "\xc3\xa1" " la letra transcrita sobre cada nota (pr" "\xc3\xb3" "xima versi" "\xc3\xb3" "n)")),
                lyricsArea.withTrimmedLeft (keysArea.getWidth() + 10), Justification::centredLeft);
}

void GraphView::drawTransport (Graphics& g)
{
    g.setColour (Palette::background.brighter (0.01f));
    g.fillRect (transportArea);
    g.setColour (Palette::panelLine);
    g.drawHorizontalLine (transportArea.getY(), (float) transportArea.getX(), (float) transportArea.getRight());

    // Tiempo: posición / largo capturado
    auto t = timeArea.toFloat();
    g.setColour (Palette::panel);
    g.fillRoundedRectangle (t, 8.0f);
    g.setColour (Palette::panelLine);
    g.drawRoundedRectangle (t.reduced (0.5f), 8.0f, 1.0f);
    g.setColour (Palette::text);
    g.setFont (Font (FontOptions (15.0f)));
    g.drawText (formatTime (processor.hostSeconds.load()) + " / " + formatTime (captureLength * Timeline::kFrameSeconds),
                t, Justification::centred);

    drawOverview (g);
}

void GraphView::drawOverview (Graphics& g)
{
    auto o = overviewArea.toFloat();
    g.setColour (Palette::panel.darker (0.3f));
    g.fillRoundedRectangle (o, 8.0f);

    auto& tl = processor.timeline;
    const int len = jmax (1, captureLength);
    const double total = jmax ((double) len, viewStart + viewLen);
    float maxLevel = 1.0e-4f;
    for (int i = 0; i < captureLength; i += 4) maxLevel = jmax (maxLevel, tl.level[i].load (std::memory_order_relaxed));

    const int cols = (int) o.getWidth();
    g.setColour (Palette::textDim.withAlpha (0.55f));
    for (int c = 0; c < cols; ++c)
    {
        const int a = (int) (total * c / cols), b = (int) (total * (c + 1) / cols);
        float lv = 0.0f;
        for (int k = a; k < jmin (b, captureLength); ++k) lv = jmax (lv, tl.level[k].load (std::memory_order_relaxed));
        const float h = (o.getHeight() * 0.42f) * std::sqrt (lv / maxLevel);
        if (h > 0.5f)
            g.drawVerticalLine ((int) o.getX() + c, o.getCentreY() - h, o.getCentreY() + h);
    }

    // Ventana visible
    const float x0 = o.getX() + (float) (viewStart / total) * o.getWidth();
    const float x1 = o.getX() + (float) ((viewStart + viewLen) / total) * o.getWidth();
    auto win = Rectangle<float> (x0, o.getY() + 1.0f, jmax (6.0f, x1 - x0), o.getHeight() - 2.0f).getIntersection (o);
    g.setColour (Palette::accent.withAlpha (0.08f));
    g.fillRoundedRectangle (win, 6.0f);
    g.setColour (Palette::text.withAlpha (0.75f));
    g.drawRoundedRectangle (win, 6.0f, 1.2f);

    // Línea de reproducción
    const float phx = o.getX() + (float) (processor.hostSeconds.load() / Timeline::kFrameSeconds / total) * o.getWidth();
    if (phx >= o.getX() && phx <= o.getRight())
    {
        g.setColour (Colours::white.withAlpha (0.8f));
        g.drawVerticalLine ((int) phx, o.getY() + 2.0f, o.getBottom() - 2.0f);
    }
}

// ================= Mouse =================

void GraphView::mouseMove (const MouseEvent& e)
{
    const int h = rollArea.contains (e.getPosition()) ? noteAt (e.position) : -1;
    if (h != hoverNote) { hoverNote = h; repaint(); }
    setMouseCursor (h >= 0 ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
}

void GraphView::mouseExit (const MouseEvent&)
{
    hoverNote = -1;
    repaint();
}

void GraphView::mouseDown (const MouseEvent& e)
{
    if (overviewArea.contains (e.getPosition()))
    {
        drag = Drag::overview;
        mouseDrag (e);
        return;
    }
    if (! rollArea.contains (e.getPosition()))
        return;

    const int hit = noteAt (e.position);
    if (e.mods.isPopupMenu())
    {
        if (hit >= 0)
        {
            if (std::find (selection.begin(), selection.end(), hit) == selection.end())
                selection = { hit };
            showNoteMenu (hit);
        }
        return;
    }

    if (hit >= 0)
    {
        const bool already = std::find (selection.begin(), selection.end(), hit) != selection.end();
        if (e.mods.isShiftDown() || e.mods.isCommandDown())
        {
            if (already) selection.erase (std::find (selection.begin(), selection.end(), hit));
            else selection.push_back (hit);
        }
        else if (! already)
        {
            selection = { hit };
        }
        drag = Drag::notes;
        dragStartY = e.position.y;
        dragOriginal.assign (notes.size(), 0.0f);
        dragPreview.assign (notes.size(), 0.0f);
        for (int idx : selection)
            if (idx >= 0 && idx < (int) notes.size())
                dragOriginal[(size_t) idx] = dragPreview[(size_t) idx] = notes[(size_t) idx].target;
    }
    else
    {
        if (! e.mods.isShiftDown()) selection.clear();
        drag = Drag::pan;
        dragStartX = e.position.x;
        dragStartY = e.position.y;
        dragStartView = viewStart;
    }
    repaint();
}

void GraphView::mouseDrag (const MouseEvent& e)
{
    if (drag == Drag::overview)
    {
        const auto o = overviewArea.toFloat();
        const double total = jmax ((double) jmax (1, captureLength), viewStart + viewLen);
        const double centre = (double) ((e.position.x - o.getX()) / o.getWidth()) * total;
        scrollToFrame (centre - viewLen * 0.5);
        followButton.setToggleState (false, dontSendNotification);
        return;
    }
    if (drag == Drag::pan)
    {
        const double dx = (double) (e.position.x - dragStartX) / rollArea.getWidth() * viewLen;
        viewStart = jmax (0.0, dragStartView - dx);
        if (std::abs (e.position.x - dragStartX) > 4.0f)
            followButton.setToggleState (false, dontSendNotification);
        repaint();
        return;
    }
    if (drag != Drag::notes)
        return;

    const float delta = (dragStartY - e.position.y) / rowHeight();
    const bool fine = e.mods.isAltDown();
    for (int idx : selection)
    {
        if (idx < 0 || idx >= (int) notes.size()) continue;
        const float wanted = dragOriginal[(size_t) idx] + delta;
        float t = wanted;
        if (! fine)
        {
            if (snap == Snap::scale) t = (float) Corrector::nearestNote (wanted, builtKey, builtScale);
            else if (snap == Snap::semitone) t = std::round (wanted);
        }
        dragPreview[(size_t) idx] = jlimit (24.0f, 96.0f, t);
    }
    repaint();
}

void GraphView::mouseUp (const MouseEvent&)
{
    if (drag == Drag::notes)
    {
        std::vector<std::pair<int, float>> changes;
        for (int idx : selection)
            if (idx >= 0 && idx < (int) notes.size() && std::abs (dragPreview[(size_t) idx] - notes[(size_t) idx].target) > 0.001f)
                changes.push_back ({ idx, dragPreview[(size_t) idx] });
        drag = Drag::none;
        if (! changes.empty())
            applyTargets (changes, "Mover nota");
        dragPreview.clear();
    }
    drag = Drag::none;
    repaint();
}

void GraphView::mouseDoubleClick (const MouseEvent& e)
{
    if (! rollArea.contains (e.getPosition())) return;
    const int hit = noteAt (e.position);
    if (hit >= 0 && notes[(size_t) hit].edited)
        applyTargets ({ { hit, (float) notes[(size_t) hit].note } }, juce::String (juce::CharPointer_UTF8 ("Volver a autom" "\xc3\xa1" "tico")));
}

void GraphView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        const double anchor = frameForX (e.position.x);
        const float ratio = (e.position.x - (float) rollArea.getX()) / (float) rollArea.getWidth();
        setViewLength (viewLen * std::pow (0.8, w.deltaY * 4.0), anchor, jlimit (0.0f, 1.0f, ratio));
    }
    else if (e.mods.isShiftDown() && std::abs (w.deltaX) < 1.0e-4f)
    {
        // Desplazamiento vertical (notas)
        const float d = w.deltaY * 6.0f;
        pitchLo += d; pitchHi += d;
        userMovedPitch = true;
        repaint();
    }
    else
    {
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        scrollToFrame (viewStart - (double) d * viewLen * 0.3);
        followButton.setToggleState (false, dontSendNotification);
    }
}

// ================= Edición =================

void GraphView::applyTargets (const std::vector<std::pair<int, float>>& noteTargets, const String& actionName)
{
    auto before = processor.getNoteEdits();
    auto after = before;
    for (const auto& [idx, target] : noteTargets)
    {
        const auto& n = notes[(size_t) idx];
        after.erase (std::remove_if (after.begin(), after.end(), [&] (const NoteEdit& e)
                     { return jmin (n.end, e.end) - jmax (n.start, e.start) > 0; }), after.end());
        if (std::abs (target - (float) n.note) > 0.001f)
            after.push_back ({ n.start, n.end, target });
    }
    std::sort (after.begin(), after.end(), [] (const NoteEdit& a, const NoteEdit& b) { return a.start < b.start; });
    processor.undoManager.beginNewTransaction (actionName);
    processor.undoManager.perform (new NoteEditAction (processor, std::move (before), std::move (after)));
    rebuildNotes();
    repaint();
}

void GraphView::showNoteMenu (int noteIndex)
{
    PopupMenu m;
    const auto& n = notes[(size_t) noteIndex];
    m.addSectionHeader (noteName ((int) std::lround (n.target)) + (selection.size() > 1 ? "  (" + String ((int) selection.size()) + " notas)" : String()));
    m.addItem (1, "Subir un semitono");
    m.addItem (2, "Bajar un semitono");
    m.addItem (3, "Subir una octava");
    m.addItem (4, "Bajar una octava");
    m.addItem (5, "Quitar los cents (nota exacta)");
    m.addSeparator();
    m.addItem (6, juce::String (juce::CharPointer_UTF8 ("Volver a autom" "\xc3\xa1" "tico")));

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [safe = Component::SafePointer<GraphView> (this)] (int result)
        {
            if (safe == nullptr || result == 0) return;
            auto& self = *safe;
            std::vector<std::pair<int, float>> changes;
            for (int idx : self.selection)
            {
                if (idx < 0 || idx >= (int) self.notes.size()) continue;
                const auto& note = self.notes[(size_t) idx];
                float t = note.target;
                switch (result)
                {
                    case 1: t += 1.0f; break;
                    case 2: t -= 1.0f; break;
                    case 3: t += 12.0f; break;
                    case 4: t -= 12.0f; break;
                    case 5: t = std::round (t); break;
                    case 6: t = (float) note.note; break;
                    default: break;
                }
                changes.push_back ({ idx, jlimit (24.0f, 96.0f, t) });
            }
            if (! changes.empty())
                self.applyTargets (changes, "Editar nota");
        });
}

void GraphView::resetAllEdits()
{
    if (processor.getNoteEdits().empty()) return;
    processor.undoManager.beginNewTransaction ("Restablecer notas");
    processor.undoManager.perform (new NoteEditAction (processor, processor.getNoteEdits(), {}));
    rebuildNotes();
    repaint();
}

String GraphView::detectKey()
{
    rebuildNotes();
    if (notes.size() < 4)
        return {};

    // Perfiles de Krumhansl-Kessler, pesados por la duración de cada nota
    static const double major[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minor[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    double hist[12] = {};
    for (const auto& n : notes)
        hist[((int) std::lround (n.meanPitch) % 12 + 12) % 12] += (double) (n.end - n.start);

    auto correlate = [&] (const double* profile, int key)
    {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += hist[(i + key) % 12]; my += profile[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double x = hist[(i + key) % 12] - mx, y = profile[i] - my;
            sxy += x * y; sxx += x * x; syy += y * y;
        }
        return sxy / std::sqrt (jmax (1.0e-9, sxx * syy));
    };

    int bestKey = 0, bestScale = 1;
    double best = -2.0;
    for (int k = 0; k < 12; ++k)
    {
        const double cMaj = correlate (major, k), cMin = correlate (minor, k);
        if (cMaj > best) { best = cMaj; bestKey = k; bestScale = 1; }
        if (cMin > best) { best = cMin; bestKey = k; bestScale = 2; }
    }

    processor.undoManager.beginNewTransaction ("Detectar tonalidad");
    auto set = [&] (const char* id, int index)
    {
        if (auto* p = dynamic_cast<AudioParameterChoice*> (processor.params.getParameter (id)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
            p->endChangeGesture();
        }
    };
    set (ParamIDs::key, bestKey);
    set (ParamIDs::scale, bestScale);
    return keyDisplayName (bestKey) + (bestScale == 1 ? " mayor" : " menor");
}
