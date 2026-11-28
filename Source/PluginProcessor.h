#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <signalsmith-stretch/signalsmith-stretch.h>
#include "PitchAnalyzer.h"
#include "Corrector.h"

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
}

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

    juce::AudioProcessorValueTreeState params;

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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfinadorProcessor)
};
