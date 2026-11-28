// Captura de pantalla de la interfaz (para revisar el diseño sin abrir un DAW).
// Uso: afinador_snapshot entrada.wav carpeta_salida
// Pasa el WAV por el plugin simulando que el DAW reproduce (así se llena la vista
// gráfica), mueve una nota como lo haría el usuario y guarda una imagen de cada pestaña.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <thread>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct FakePlayHead : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setTimeInSamples (position);
        info.setTimeInSeconds ((double) position / 44100.0);
        info.setIsPlaying (true);
        info.setBpm (96.0);
        info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return info;
    }
    int64_t position = 0;
};

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("uso: afinador_snapshot in.wav carpeta\n"); return 1; }
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (argv[1])));
    if (! reader) return 1;
    const int block = 512;
    const double sr = reader->sampleRate;
    const int len = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> in (2, len);
    reader->read (&in, 0, len, 0, true, true);

    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto* proc = dynamic_cast<AfinadorProcessor*> (base.get());
    FakePlayHead head;
    proc->setPlayHead (&head);
    proc->setPlayConfigDetails (2, 2, sr, block);
    proc->prepareToPlay (sr, block);
    if (auto* k = proc->params.getParameter ("scale")) k->setValueNotifyingHost (k->convertTo0to1 (1.0f));

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, block);
    const int latency = proc->getLatencySamples();
    for (int pos = 0; pos < len + latency; pos += block)
    {
        buf.clear();
        const int n = juce::jmin (block, juce::jmax (0, len - pos));
        for (int c = 0; c < 2; ++c) if (n > 0) buf.copyFrom (c, 0, in, c, pos, n);
        head.position = pos - latency;   // el DAW compensa la latencia del plugin
        proc->processBlock (buf, midi);
        std::this_thread::sleep_for (std::chrono::microseconds ((int) (0.5e6 * block / sr)));
    }
    proc->hostSeconds.store (len / sr * 0.42);
    std::printf ("capturado: %d cuadros\n", proc->timeline.length.load());

    std::unique_ptr<AfinadorEditor> editor (dynamic_cast<AfinadorEditor*> (proc->createEditor()));
    editor->setSize (1220, 740);
    GraphView* graph = nullptr;
    for (auto* c : editor->getChildren())
        if (auto* g = dynamic_cast<GraphView*> (c)) graph = g;
    graph->refreshNow();
    std::printf ("notas: %d\n", (int) graph->getNotes().size());
    std::printf ("tonalidad: %s\n", graph->detectKey().toRawUTF8());
    graph->refreshNow();
    graph->zoomToFit();

    // Mover una nota dos semitonos (como si el usuario la arrastrara)
    if (graph->getNotes().size() > 6)
    {
        auto n = graph->getNotes().front();
        for (const auto& c : graph->getNotes())
            if (c.end - c.start > n.end - n.start) n = c;
        proc->setNoteEdits ({ { n.start, n.end, (float) n.note + 2.0f } });
        graph->refreshNow();

        // Segunda pasada: la nota editada debe sonar dos semitonos más arriba
        proc->prepareToPlay (sr, block);
        for (int pos = 0; pos < len + latency; pos += block)
        {
            buf.clear();
            const int cnt = juce::jmin (block, juce::jmax (0, len - pos));
            for (int c = 0; c < 2; ++c) if (cnt > 0) buf.copyFrom (c, 0, in, c, pos, cnt);
            head.position = pos - latency;
            proc->processBlock (buf, midi);
            std::this_thread::sleep_for (std::chrono::microseconds ((int) (0.5e6 * block / sr)));
        }
        double sum = 0; int count = 0;
        for (int f = n.start + (n.end - n.start) / 4; f < n.end - (n.end - n.start) / 4; ++f)
        {
            const float c = proc->timeline.corrected[f].load();
            if (c > 0) { sum += c; ++count; }
        }
        std::printf ("nota editada: original %d (cantado %.2f), destino %d, resultado medio %.2f\n",
                     n.note, n.meanPitch, n.note + 2, count ? sum / count : 0.0);
    }

    const juce::File dir (argv[2]);
    dir.createDirectory();
    for (int shot = 0; shot < 4; ++shot)
    {
        const int tab = shot == 3 ? 1 : shot;
        const bool zoomed = shot == 3;
        proc->uiTab = tab;
        std::unique_ptr<AfinadorEditor> ed (dynamic_cast<AfinadorEditor*> (proc->createEditor()));
        ed->setSize (1220, 740);
        for (auto* c : ed->getChildren())
            if (auto* g = dynamic_cast<GraphView*> (c)) { g->refreshNow(); g->zoomToFit(); if (zoomed) g->setVisibleSeconds (len / sr * 0.25, 6.0); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile ("vista" + juce::String (shot) + ".png"));
        out.setPosition (0); out.truncate();
        png.writeImageToStream (img, out);
    }
    editor = nullptr;
    proc->setPlayHead (nullptr);
    return 0;
}
