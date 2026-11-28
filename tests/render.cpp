// Prueba fuera de línea: pasa un WAV por el plugin y escribe el resultado.
// Uso: afinador_render entrada.wav salida.wav [id=valor ...]
// Simula tiempo real (el detector corre en su propio hilo) y descarta la latencia reportada.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <thread>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("uso: afinador_render in.wav out.wav [id=valor ...]\n"); return 1; }
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (argv[1])));
    if (! reader) { std::printf ("no pude leer %s\n", argv[1]); return 1; }

    const int block = 512;
    const double sr = reader->sampleRate;
    const int len = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> in (2, len);
    reader->read (&in, 0, len, 0, true, true);

    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    proc->setPlayConfigDetails (2, 2, sr, block);
    // Parámetros opcionales como id=valor (ej. retune=0 vibrato=0 humanize=0 key=2 scale=1)
    for (int a = 3; a < argc; ++a)
    {
        const juce::String arg (argv[a]);
        for (auto* p : proc->getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (rp->getParameterID() == arg.upToFirstOccurrenceOf ("=", false, false))
                    rp->setValueNotifyingHost (rp->convertTo0to1 (arg.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    }
    proc->prepareToPlay (sr, block);
    const int latency = proc->getLatencySamples();
    std::printf ("latencia: %d muestras (%.1f ms)\n", latency, 1000.0 * latency / sr);

    juce::AudioBuffer<float> out (2, len + latency + block);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, block);
    for (int pos = 0; pos < len + latency; pos += block)
    {
        buf.clear();
        const int n = juce::jmin (block, juce::jmax (0, len - pos));
        for (int c = 0; c < 2; ++c) if (n > 0) buf.copyFrom (c, 0, in, c, pos, n);
        proc->processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, buf, c, 0, block);
        std::this_thread::sleep_for (std::chrono::microseconds ((int) (1.0e6 * block / sr)));
    }

    juce::File outFile (argv[2]); outFile.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (new juce::FileOutputStream (outFile), sr, 2, 24, {}, 0));
    writer->writeFromAudioSampleBuffer (out, latency, len);
    std::printf ("listo: %s\n", argv[2]);
    return 0;
}
