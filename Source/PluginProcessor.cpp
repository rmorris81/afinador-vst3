#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // Retardo con el que se leen los resultados del detector. Cubre el contexto futuro
    // que necesita SwiftF0 (10 cuadros), el lote (8 cuadros) y un margen para el hilo.
    constexpr double kAnalysisDelaySeconds = 0.50;
    constexpr int kSubBlock = 64;
}

AfinadorProcessor::AfinadorProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, &undoManager, "Afinador", createLayout())
{
    pKey = params.getRawParameterValue (ParamIDs::key);
    pScale = params.getRawParameterValue (ParamIDs::scale);
    pRetune = params.getRawParameterValue (ParamIDs::retune);
    pHumanize = params.getRawParameterValue (ParamIDs::humanize);
    pVibrato = params.getRawParameterValue (ParamIDs::vibrato);
    pTolerance = params.getRawParameterValue (ParamIDs::tolerance);
    pFormant = params.getRawParameterValue (ParamIDs::formant);
    pMix = params.getRawParameterValue (ParamIDs::mix);
    pOutput = params.getRawParameterValue (ParamIDs::output);
    pActive = params.getRawParameterValue (ParamIDs::active);
    pSensitivity = params.getRawParameterValue (ParamIDs::sensitivity);
    frameToTimeline.fill (-1);
}

juce::AudioProcessorValueTreeState::ParameterLayout AfinadorProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::key, 1 }, "Tonalidad",
        kKeyNames, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::scale, 1 }, "Escala",
        kScaleNames, 0));

    NormalisableRange<float> retuneRange (0.0f, 400.0f, 0.1f);
    retuneRange.setSkewForCentre (40.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::retune, 1 }, "Velocidad",
        retuneRange, 20.0f, AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::humanize, 1 }, "Humanizar",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::vibrato, 1 }, "Vibrato",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::tolerance, 1 }, "Tolerancia",
        NormalisableRange<float> (0.0f, 50.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("ct")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::formant, 1 }, "Formantes",
        NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, AudioParameterFloatAttributes().withLabel ("st")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::mix, 1 }, "Mezcla",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::output, 1 }, "Salida",
        NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::active, 1 }, "Correccion activa", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::sensitivity, 1 }, "Umbral de voz",
        NormalisableRange<float> (50.0f, 95.0f, 0.1f), 80.0f, AudioParameterFloatAttributes().withLabel ("%")));
    return layout;
}

bool AfinadorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void AfinadorProcessor::prepareToPlay (double newSampleRate, int samplesPerBlock)
{
    sampleRate = newSampleRate;
    samplesPerFrame = sampleRate * PitchAnalyzer::kFrameSeconds;
    const int channels = juce::jmax (1, getTotalNumOutputChannels());

    analyzer.prepare (sampleRate, samplesPerBlock);
    corrector.reset();
    shiftRing.fill (0.0f);
    nextFrame = 0;
    samplePosition = 0;
    frameToTimeline.fill (-1);
    frameLevel.fill (0.0f);
    levelFrame = 0; levelAcc = 0.0; levelCount = 0;
    outputGain.reset (sampleRate, 0.05);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));

    stretch.presetDefault (channels, (float) sampleRate);
    stretch.setTransposeSemitones (0.0f);
    stretchInputLatency = stretch.inputLatency();
    stretchOutputLatency = stretch.outputLatency();

    analysisDelaySamples = (int) std::ceil (kAnalysisDelaySeconds * sampleRate);

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, (juce::uint32) channels };
    analysisDelay.prepare (spec);
    analysisDelay.setMaximumDelayInSamples (analysisDelaySamples + 8);
    analysisDelay.setDelay ((float) analysisDelaySamples);
    dryDelay.prepare (spec);
    dryDelay.setMaximumDelayInSamples (stretchInputLatency + stretchOutputLatency + 8);
    dryDelay.setDelay ((float) (stretchInputLatency + stretchOutputLatency));

    work.setSize (channels, samplesPerBlock);
    monoBuffer.setSize (1, samplesPerBlock);

    setLatencySamples (analysisDelaySamples + stretchInputLatency + stretchOutputLatency);
}

CorrectorSettings AfinadorProcessor::readSettings() const
{
    CorrectorSettings s;
    s.key = (int) pKey->load();
    s.scale = (int) pScale->load();
    s.retuneMs = pRetune->load();
    s.humanize = pHumanize->load() * 0.01f;
    s.vibrato = pVibrato->load() * 0.01f;
    s.toleranceCents = pTolerance->load();
    s.confidenceThreshold = pSensitivity->load() * 0.01f;
    return s;
}

float AfinadorProcessor::shiftForFrame (int64_t frame, const CorrectorSettings& s)
{
    // Calcula, en orden, la corrección de todos los cuadros hasta 'frame'
    while (nextFrame <= frame)
    {
        float hz = 0.0f, conf = 0.0f;
        if (nextFrame < 0 || ! analyzer.getFrame (nextFrame, hz, conf))
            hz = conf = 0.0f;

        // Cuadro de la canción al que pertenece este cuadro (si el DAW estaba reproduciendo)
        const auto ringIdx = (size_t) (nextFrame % kFrameRing);
        const int tl = (nextFrame >= 0 && nextFrame < levelFrame) ? frameToTimeline[ringIdx] : -1;
        const float forced = tl >= 0 ? timeline.targetAt (tl) : 0.0f;

        const float shift = corrector.process (hz, conf, s, (float) PitchAnalyzer::kFrameSeconds, forced);
        if (tl >= 0 && captureEnabled.load (std::memory_order_relaxed))
        {
            const float det = corrector.lastDetectedMidi;
            timeline.write (tl, det, det > 0.0f ? det + shift : 0.0f, frameLevel[ringIdx]);
        }
       #if AFINADOR_DEBUG_FRAMES
        if (nextFrame % 25 == 0)
            std::fprintf (stderr, "f=%lld avail=%lld hz=%.1f conf=%.2f shift=%.3f\n", (long long) nextFrame,
                          (long long) analyzer.framesAvailable(), hz, conf, shift);
       #endif
        shiftRing[(size_t) (((nextFrame % kShiftRing) + kShiftRing) % kShiftRing)] = shift;

        // Datos para la interfaz
        const int w = historyWrite.load (std::memory_order_relaxed);
        const float det = corrector.lastDetectedMidi;
        historyDetected[(size_t) w].store (det, std::memory_order_relaxed);
        historyCorrected[(size_t) w].store (det > 0.0f ? det + shift : 0.0f, std::memory_order_relaxed);
        historyWrite.store ((w + 1) % kHistory, std::memory_order_release);
        if (det > 0.0f)
        {
            displayNote.store (corrector.targetMidi, std::memory_order_relaxed);
            displayCents.store ((det - corrector.targetMidi) * 100.0f, std::memory_order_relaxed);
        }
        else
        {
            displayNote.store (-1.0f, std::memory_order_relaxed);
        }
        ++nextFrame;
    }
    return shiftRing[(size_t) (((frame % kShiftRing) + kShiftRing) % kShiftRing)];
}

void AfinadorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int channels = juce::jmin (buffer.getNumChannels(), work.getNumChannels());
    if (numSamples == 0 || channels == 0)
        return;
    if (numSamples > work.getNumSamples())
    {
        // El host mandó un bloque mayor al anunciado: se procesa en trozos
        for (int start = 0; start < numSamples; start += work.getNumSamples())
        {
            const int len = juce::jmin (work.getNumSamples(), numSamples - start);
            juce::AudioBuffer<float> part (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, len);
            juce::MidiBuffer none;
            processBlock (part, none);
        }
        return;
    }

    // 1. Audio mono al detector
    auto* mono = monoBuffer.getWritePointer (0);
    juce::FloatVectorOperations::copy (mono, buffer.getReadPointer (0), numSamples);
    for (int c = 1; c < channels; ++c)
        juce::FloatVectorOperations::add (mono, buffer.getReadPointer (c), numSamples);
    if (channels > 1)
        juce::FloatVectorOperations::multiply (mono, 1.0f / (float) channels, numSamples);
    analyzer.pushAudio (mono, numSamples);
    trackHost (numSamples, mono);

    // 2. Retardo fijo para que el análisis vaya por delante del audio que se corrige
    for (int c = 0; c < channels; ++c)
    {
        auto* in = buffer.getReadPointer (c);
        auto* out = work.getWritePointer (c);
        for (int i = 0; i < numSamples; ++i)
        {
            analysisDelay.pushSample (c, in[i]);
            out[i] = analysisDelay.popSample (c);
        }
    }

    // 3. Re-afinación por sub-bloques con la curva de corrección
    const auto settings = readSettings();
    stretch.setFormantSemitones (pFormant->load(), true);
    stretch.setFormantBase (0.0f);

    float* outPtrs[8] {};
    float* inPtrs[8] {};
    for (int start = 0; start < numSamples; start += kSubBlock)
    {
        const int len = juce::jmin (kSubBlock, numSamples - start);
        // Instante (en la entrada original) del cuadro que el estirador sintetiza ahora:
        // va 'inputLatency' muestras por detrás de lo que se le entrega
        double t = (double) (samplePosition + start - analysisDelaySamples - stretchInputLatency);
       #if AFINADOR_DEBUG_FRAMES
        static const double dbgOffset = std::atof (std::getenv ("AFINADOR_OFFSET_MS") ? std::getenv ("AFINADOR_OFFSET_MS") : "0");
        t += dbgOffset * 0.001 * sampleRate;
       #endif
        const double framePos = t / samplesPerFrame;
        const auto f0 = (int64_t) std::floor (framePos);
        const float frac = (float) (framePos - (double) f0);
        const float s0 = shiftForFrame (f0, settings);
        const float s1 = shiftForFrame (f0 + 1, settings);
        const bool active = pActive->load() > 0.5f;
        stretch.setTransposeSemitones (active ? s0 + frac * (s1 - s0) : 0.0f, 8000.0f / (float) sampleRate);

        for (int c = 0; c < channels; ++c)
        {
            inPtrs[c] = work.getWritePointer (c) + start;
            outPtrs[c] = buffer.getWritePointer (c) + start;
        }
        // Signalsmith procesa en el mismo buffer: se copia la entrada primero
        stretch.process (inPtrs, len, outPtrs, len);
    }

    // 4. Mezcla con la señal seca alineada
    const float wet = pMix->load() * 0.01f;
    for (int c = 0; c < channels; ++c)
    {
        auto* dry = work.getWritePointer (c);
        auto* out = buffer.getWritePointer (c);
        for (int i = 0; i < numSamples; ++i)
        {
            dryDelay.pushSample (c, dry[i]);
            const float d = dryDelay.popSample (c);
            out[i] = wet * out[i] + (1.0f - wet) * d;
        }
    }
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
    if (outputGain.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = outputGain.getNextValue();
            for (int c = 0; c < channels; ++c)
                buffer.getWritePointer (c)[i] *= g;
        }
    }
    else if (std::abs (outputGain.getTargetValue() - 1.0f) > 1.0e-6f)
    {
        for (int c = 0; c < channels; ++c)
            buffer.applyGain (c, 0, numSamples, outputGain.getTargetValue());
    }
    for (int c = channels; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);

    samplePosition += numSamples;
}

void AfinadorProcessor::trackHost (int numSamples, const float* mono)
{
    bool playing = false, havePosition = false;
    double position = 0.0;   // en muestras desde el inicio del proyecto
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto samples = pos->getTimeInSamples())
            {
                position = (double) *samples;
                havePosition = true;
            }
            else if (auto secs = pos->getTimeInSeconds())
            {
                position = *secs * sampleRate;
                havePosition = true;
            }
            playing = havePosition && (pos->getIsPlaying() || pos->getIsRecording());
            if (auto bpm = pos->getBpm()) hostBpm.store (*bpm);
            if (auto sig = pos->getTimeSignature())
            {
                hostSigNum.store (juce::jmax (1, sig->numerator));
                hostSigDen.store (juce::jmax (1, sig->denominator));
            }
        }
    }
    // El DAW informa la posición de lo que se escucha (ya compensada por la latencia del
    // plugin), así que el audio que entra ahora corresponde a 'latencia' muestras más adelante
    double inputOffset = havePosition ? (double) getLatencySamples() : 0.0;
    if (! havePosition && wrapperType == wrapperType_Standalone)
    {
        // Sin DAW: el reloj es el propio audio que entra (micrófono)
        position = (double) samplePosition;
        playing = true;
    }
    hostPlaying.store (playing);
    if (playing)
        hostSeconds.store (position / sampleRate);
    position += inputOffset;

    // Volumen por cuadro y posición de cada cuadro del detector en la canción
    for (int i = 0; i < numSamples; ++i)
    {
        levelAcc += (double) mono[i] * (double) mono[i];
        ++levelCount;
        if ((double) (samplePosition + i + 1) >= (double) (levelFrame + 1) * samplesPerFrame)
        {
            const auto idx = (size_t) (levelFrame % kFrameRing);
            frameLevel[idx] = (float) std::sqrt (levelAcc / (double) juce::jmax (1, levelCount));
            const double frameStart = (double) levelFrame * samplesPerFrame;
            frameToTimeline[idx] = playing
                ? (int) std::llround ((position + (frameStart - (double) samplePosition)) / sampleRate / Timeline::kFrameSeconds)
                : -1;
            ++levelFrame;
            levelAcc = 0.0;
            levelCount = 0;
        }
    }
}

void AfinadorProcessor::setNoteEdits (std::vector<NoteEdit> edits)
{
    noteEdits = std::move (edits);
    timeline.clearTargets();
    for (const auto& e : noteEdits)
        timeline.setTarget (e.start, e.end, e.midi);
}

void AfinadorProcessor::clearCapture()
{
    timeline.clearCapture();
}

namespace
{
    juce::String packFloats (const std::atomic<float>* data, int count)
    {
        juce::MemoryOutputStream raw;
        {
            juce::GZIPCompressorOutputStream gz (raw, 6);
            for (int i = 0; i < count; ++i)
                gz.writeFloat (data[i].load (std::memory_order_relaxed));
        }
        return raw.getMemoryBlock().toBase64Encoding();
    }

    void unpackFloats (const juce::String& text, std::atomic<float>* data, int maxCount)
    {
        juce::MemoryBlock block;
        if (! block.fromBase64Encoding (text))
            return;
        juce::MemoryInputStream in (block, false);
        juce::GZIPDecompressorInputStream gz (in);
        for (int i = 0; i < maxCount && ! gz.isExhausted(); ++i)
            data[i].store (gz.readFloat(), std::memory_order_relaxed);
    }
}

void AfinadorProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("AfinadorState");
    root.setAttribute ("version", 2);
    if (auto xml = params.copyState().createXml())
        root.addChildElement (xml.release());

    auto* edits = root.createNewChildElement ("Ediciones");
    for (const auto& e : noteEdits)
    {
        auto* n = edits->createNewChildElement ("Nota");
        n->setAttribute ("inicio", e.start);
        n->setAttribute ("fin", e.end);
        n->setAttribute ("midi", (double) e.midi);
    }

    const int len = timeline.length.load();
    auto* cap = root.createNewChildElement ("Captura");
    cap->setAttribute ("largo", len);
    cap->setAttribute ("activa", captureEnabled.load());
    if (len > 0)
    {
        cap->setAttribute ("detectado", packFloats (timeline.detected.get(), len));
        cap->setAttribute ("corregido", packFloats (timeline.corrected.get(), len));
        cap->setAttribute ("volumen", packFloats (timeline.level.get(), len));
    }

    auto* ui = root.createNewChildElement ("Interfaz");
    ui->setAttribute ("pestana", uiTab);
    ui->setAttribute ("ancho", uiWidth);
    ui->setAttribute ("alto", uiHeight);

    copyXmlToBinary (root, destData);
}

void AfinadorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    // Formato de la v0.1: solo parámetros
    if (xml->hasTagName (params.state.getType()))
    {
        params.replaceState (juce::ValueTree::fromXml (*xml));
        return;
    }
    if (! xml->hasTagName ("AfinadorState"))
        return;

    if (auto* p = xml->getChildByName (params.state.getType()))
        params.replaceState (juce::ValueTree::fromXml (*p));

    std::vector<NoteEdit> edits;
    if (auto* e = xml->getChildByName ("Ediciones"))
        for (auto* n : e->getChildWithTagNameIterator ("Nota"))
            edits.push_back ({ n->getIntAttribute ("inicio"), n->getIntAttribute ("fin"), (float) n->getDoubleAttribute ("midi") });
    setNoteEdits (std::move (edits));

    if (auto* cap = xml->getChildByName ("Captura"))
    {
        timeline.clearCapture();
        const int len = juce::jlimit (0, Timeline::kMaxFrames, cap->getIntAttribute ("largo"));
        captureEnabled.store (cap->getBoolAttribute ("activa", true));
        if (len > 0)
        {
            unpackFloats (cap->getStringAttribute ("detectado"), timeline.detected.get(), len);
            unpackFloats (cap->getStringAttribute ("corregido"), timeline.corrected.get(), len);
            unpackFloats (cap->getStringAttribute ("volumen"), timeline.level.get(), len);
            timeline.length.store (len);
            timeline.version.fetch_add (1);
        }
    }

    if (auto* ui = xml->getChildByName ("Interfaz"))
    {
        uiTab = juce::jlimit (0, 2, ui->getIntAttribute ("pestana", 1));
        uiWidth = ui->getIntAttribute ("ancho");
        uiHeight = ui->getIntAttribute ("alto");
    }
    undoManager.clearUndoHistory();
}

juce::AudioProcessorEditor* AfinadorProcessor::createEditor()
{
    return new AfinadorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AfinadorProcessor();
}
