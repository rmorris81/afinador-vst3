#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

// Detector de tono SwiftF0 (Nieradzik, 2025, MIT) corriendo en un hilo aparte.
//
// El hilo de audio solo baja la señal a 16 kHz y la deja en una cola sin bloqueo.
// El hilo de análisis corre el modelo por lotes y publica, por cada cuadro de 16 ms,
// la frecuencia y la confianza. El procesador lee esos cuadros con un retardo fijo
// (ver kAnalysisDelaySeconds), así que nunca espera al análisis.
class PitchAnalyzer : private juce::Thread
{
public:
    static constexpr int kModelRate = 16000;
    static constexpr int kHop = 256;               // 16 ms por cuadro
    static constexpr int kLeftFrames = 11;         // contexto previo que pide el modelo
    static constexpr int kLookaheadFrames = 10;    // contexto futuro que pide el modelo
    static constexpr int kBatchFrames = 8;         // cuadros nuevos por cada ejecución
    static constexpr double kFrameSeconds = double(kHop) / kModelRate;

    PitchAnalyzer();
    ~PitchAnalyzer() override;

    void prepare(double hostSampleRate, int maxBlockSize);
    void reset();

    // Hilo de audio: entrega audio mono a la tasa del host.
    void pushAudio(const float* mono, int numSamples) noexcept;

    // Hilo de audio / interfaz: cuadro analizado más reciente disponible (exclusivo).
    int64_t framesAvailable() const noexcept { return available.load(std::memory_order_acquire); }

    // Lee el cuadro 'frame' (si ya está disponible). Devuelve false si todavía no.
    bool getFrame(int64_t frame, float& hz, float& confidence) const noexcept;

    bool isModelLoaded() const noexcept { return modelLoaded; }

private:
    void run() override;
    bool runModel(const float* audio, int numSamples, std::vector<float>& pitch, std::vector<float>& conf);

    // Bajada a 16 kHz
    double hostRate = 44100.0;
    juce::dsp::IIR::Filter<float> antiAlias1, antiAlias2;
    juce::LagrangeInterpolator resampler;
    std::vector<float> filtered, resampled;
    int64_t totalIn = 0, totalOut = 0;

    // Cola hilo de audio -> hilo de análisis
    juce::AbstractFifo fifo { 1 << 17 };
    std::vector<float> fifoData = std::vector<float>(size_t(1 << 17));

    // Estado del hilo de análisis
    std::vector<float> history;      // audio a 16 kHz desde 'historyStartFrame'
    int64_t historyStartFrame = 0;
    int64_t emitted = 0;

    // Resultados, indexados por cuadro absoluto (anillo)
    static constexpr int kRing = 8192;
    std::array<float, kRing> ringHz {}, ringConf {};
    std::atomic<int64_t> available { 0 };

    struct Model;
    std::unique_ptr<Model> model;
    bool modelLoaded = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchAnalyzer)
};
