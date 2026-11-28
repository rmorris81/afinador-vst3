#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <signalsmith-stretch/signalsmith-stretch.h>
#include "PitchAnalyzer.h"
#include "Corrector.h"
#include "Timeline.h"

namespace ParamIDs
{
    inline constexpr auto key = "key";
    inline constexpr auto scale = "scale";
    inline constexpr auto retune = "retune";
    inline constexpr auto humanize = "humanize";
    inline constexpr auto vibrato = "vibrato";
    inline constexpr auto tolerance = "tolerance";
    inline constexpr auto formant = "formant";
    inline constexpr auto mix = "mix";
    inline constexpr auto output = "output";
    inline constexpr auto active = "active";
    inline constexpr auto sensitivity = "sensitivity";
}

inline const juce::StringArray kKeyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
inline const juce::StringArray kScaleNames { "Cromatica", "Mayor", "Menor", "Pentatonica mayor", "Pentatonica menor", "Blues" };

class AfinadorProcessor : public juce::AudioProcessor
{
public:
    AfinadorProcessor();
    ~AfinadorProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState params;

    // ----- Vista gráfica -----
    Timeline timeline;
    std::atomic<bool> captureEnabled { true };
    std::atomic<double> hostSeconds { 0.0 };   // posición del DAW (lo que se escucha)
    std::atomic<bool> hostPlaying { false };
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<int> hostSigNum { 4 }, hostSigDen { 4 };

    // Ediciones de notas (solo hilo de la interfaz). Se guardan con el proyecto.
    const std::vector<NoteEdit>& getNoteEdits() const { return noteEdits; }
    void setNoteEdits (std::vector<NoteEdit>);   // reemplaza todo y actualiza 'timeline.target'
    void clearCapture();

    // Estado de la interfaz que se recuerda con el proyecto
    int uiTab = 1;
    int uiWidth = 0, uiHeight = 0;

    // ----- Datos para la interfaz (escritos por el hilo de audio) -----
    static constexpr int kHistory = 512;
    std::array<std::atomic<float>, kHistory> historyDetected {}, historyCorrected {};
    std::atomic<int> historyWrite { 0 };
    std::atomic<float> displayNote { -1.0f };   // nota objetivo (MIDI), -1 sin voz
    std::atomic<float> displayCents { 0.0f };   // desvío de la voz respecto de la nota
    bool isDetectorReady() const noexcept { return analyzer.isModelLoaded(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    CorrectorSettings readSettings() const;
    float shiftForFrame (int64_t frame, const CorrectorSettings& s);
    void trackHost (int numSamples, const float* mono);

    std::vector<NoteEdit> noteEdits;

    // Por cada cuadro del detector: a qué cuadro de la línea de tiempo del DAW corresponde
    // (-1 si el DAW no estaba reproduciendo) y su volumen
    static constexpr int kFrameRing = 8192;
    std::array<int, kFrameRing> frameToTimeline {};
    std::array<float, kFrameRing> frameLevel {};
    int64_t levelFrame = 0;
    double levelAcc = 0.0;
    int levelCount = 0;
    juce::SmoothedValue<float> outputGain;

    PitchAnalyzer analyzer;
    Corrector corrector;
    signalsmith::stretch::SignalsmithStretch<float> stretch;

    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> analysisDelay, dryDelay;
    juce::AudioBuffer<float> work, monoBuffer;

    double sampleRate = 44100.0;
    double samplesPerFrame = 705.6;
    int analysisDelaySamples = 0;
    int stretchInputLatency = 0, stretchOutputLatency = 0;
    int64_t samplePosition = 0;   // muestras de entrada procesadas desde prepare

    static constexpr int kShiftRing = 4096;
    std::array<float, kShiftRing> shiftRing {};
    int64_t nextFrame = 0;

    std::atomic<float>* pKey = nullptr; std::atomic<float>* pScale = nullptr;
    std::atomic<float>* pRetune = nullptr; std::atomic<float>* pHumanize = nullptr;
    std::atomic<float>* pVibrato = nullptr; std::atomic<float>* pTolerance = nullptr;
    std::atomic<float>* pFormant = nullptr; std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pOutput = nullptr; std::atomic<float>* pActive = nullptr;
    std::atomic<float>* pSensitivity = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfinadorProcessor)
};
