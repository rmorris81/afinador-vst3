#include "PitchAnalyzer.h"
#include "BinaryData.h"

#if ! AFINADOR_NO_ONNX
 #include <onnxruntime_cxx_api.h>
#endif

struct PitchAnalyzer::Model
{
#if ! AFINADOR_NO_ONNX
    Ort::Env env { ORT_LOGGING_LEVEL_WARNING, "afinador" };
    std::unique_ptr<Ort::Session> session;
    Ort::MemoryInfo memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
#endif
};

PitchAnalyzer::PitchAnalyzer() : juce::Thread ("Afinador analisis")
{
    model = std::make_unique<Model>();
#if ! AFINADOR_NO_ONNX
    try
    {
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads (1);
        options.SetInterOpNumThreads (1);
        options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
        model->session = std::make_unique<Ort::Session> (model->env,
                                                         BinaryData::swift_f0_onnx,
                                                         (size_t) BinaryData::swift_f0_onnxSize,
                                                         options);
        modelLoaded = true;
    }
    catch (const std::exception& e)
    {
        DBG ("Afinador: no se pudo cargar el modelo: " << e.what());
        modelLoaded = false;
    }
#endif
}

PitchAnalyzer::~PitchAnalyzer()
{
    stopThread (2000);
}

void PitchAnalyzer::prepare (double hostSampleRate, int maxBlockSize)
{
    stopThread (2000);

    hostRate = hostSampleRate;
    auto coeffs = juce::dsp::IIR::Coefficients<float>::makeLowPass (hostRate, 7000.0f, 0.54f);
    auto coeffs2 = juce::dsp::IIR::Coefficients<float>::makeLowPass (hostRate, 7000.0f, 1.31f);
    antiAlias1.coefficients = coeffs;
    antiAlias2.coefficients = coeffs2;

    filtered.assign ((size_t) maxBlockSize, 0.0f);
    resampled.assign ((size_t) (maxBlockSize * kModelRate / hostRate) + 16, 0.0f);

    reset();
    startThread (juce::Thread::Priority::high);
}

void PitchAnalyzer::reset()
{
    const bool wasRunning = isThreadRunning();
    stopThread (2000);

    antiAlias1.reset();
    antiAlias2.reset();
    resampler.reset();
    totalIn = totalOut = 0;
    fifo.reset();
    history.clear();
    historyStartFrame = 0;
    emitted = 0;
    ringHz.fill (0.0f);
    ringConf.fill (0.0f);
    available.store (0, std::memory_order_release);

    if (wasRunning)
        startThread (juce::Thread::Priority::high);
}

void PitchAnalyzer::pushAudio (const float* mono, int numSamples) noexcept
{
    if (numSamples <= 0 || (size_t) numSamples > filtered.size())
        return;

    for (int i = 0; i < numSamples; ++i)
        filtered[(size_t) i] = antiAlias2.processSample (antiAlias1.processSample (mono[i]));

    // Cuántas muestras a 16 kHz corresponden a todo lo recibido hasta ahora
    const double ratio = hostRate / kModelRate;
    totalIn += numSamples;
    const auto target = (int64_t) std::floor ((double) totalIn / ratio);
    const int produced = (int) juce::jlimit<int64_t> (0, (int64_t) resampled.size(), target - totalOut);
    if (produced > 0)
        resampler.process (ratio, filtered.data(), resampled.data(), produced, numSamples, 0);
    totalOut += produced;

    int start1, size1, start2, size2;
    fifo.prepareToWrite (produced, start1, size1, start2, size2);
    if (size1 > 0) std::copy_n (resampled.data(), size1, fifoData.data() + start1);
    if (size2 > 0) std::copy_n (resampled.data() + size1, size2, fifoData.data() + start2);
    fifo.finishedWrite (size1 + size2);
    notify();
}

bool PitchAnalyzer::getFrame (int64_t frame, float& hz, float& confidence) const noexcept
{
    const auto avail = available.load (std::memory_order_acquire);
    if (frame < 0 || frame >= avail || frame < avail - kRing + 64)
        return false;
    const auto idx = (size_t) (frame % kRing);
    hz = ringHz[idx];
    confidence = ringConf[idx];
    return true;
}

void PitchAnalyzer::run()
{
    std::vector<float> pitch, conf;
    while (! threadShouldExit())
    {
        // 1. Traer audio nuevo de la cola
        const int ready = fifo.getNumReady();
        if (ready > 0)
        {
            int start1, size1, start2, size2;
            fifo.prepareToRead (ready, start1, size1, start2, size2);
            history.insert (history.end(), fifoData.begin() + start1, fifoData.begin() + start1 + size1);
            history.insert (history.end(), fifoData.begin() + start2, fifoData.begin() + start2 + size2);
            fifo.finishedRead (size1 + size2);
        }

        // 2. ¿Hay suficientes cuadros para un lote con su contexto futuro?
        const int64_t totalFrames = historyStartFrame + (int64_t) history.size() / kHop;
        if (totalFrames >= emitted + kBatchFrames + kLookaheadFrames)
        {
            const int64_t left = juce::jmax<int64_t> (historyStartFrame, emitted - kLeftFrames);
            const int64_t end = emitted + kBatchFrames + kLookaheadFrames;
            const auto offset = (size_t) ((left - historyStartFrame) * kHop);
            const auto count = (int) ((end - left) * kHop);

            const bool ok = runModel (history.data() + offset, count, pitch, conf);
            for (int64_t f = emitted; f < emitted + kBatchFrames; ++f)
            {
                const auto local = (size_t) (f - left);
                const auto idx = (size_t) (f % kRing);
                ringHz[idx] = (ok && local < pitch.size()) ? pitch[local] : 0.0f;
                ringConf[idx] = (ok && local < conf.size()) ? conf[local] : 0.0f;
            }
            emitted += kBatchFrames;
            available.store (emitted, std::memory_order_release);

            // 3. Descartar audio que ya no hace falta como contexto
            const int64_t keepFrom = emitted - kLeftFrames;
            if (keepFrom > historyStartFrame)
            {
                const auto drop = (size_t) ((keepFrom - historyStartFrame) * kHop);
                history.erase (history.begin(), history.begin() + (std::ptrdiff_t) drop);
                historyStartFrame = keepFrom;
            }
            continue; // puede haber otro lote listo
        }

        wait (20);
    }
}

// Detector de respaldo (YIN, de Cheveigné y Kawahara, 2002) por si el modelo no carga.
static void runYin (const float* audio, int numSamples, std::vector<float>& pitch, std::vector<float>& conf)
{
    constexpr int W = 1024;
    constexpr int tauMin = PitchAnalyzer::kModelRate / 1100, tauMax = PitchAnalyzer::kModelRate / 65;
    const int frames = numSamples / PitchAnalyzer::kHop;
    pitch.assign ((size_t) frames, 0.0f);
    conf.assign ((size_t) frames, 0.0f);
    std::vector<float> d ((size_t) tauMax + 2);

    for (int f = 0; f < frames; ++f)
    {
        const int start = (int) ((f + 0.5) * PitchAnalyzer::kHop) - W / 2;
        if (start < 0 || start + W + tauMax > numSamples)
            continue;
        const float* x = audio + start;
        float energy = 0.0f;
        for (int i = 0; i < W; ++i) energy += x[i] * x[i];
        if (energy < 1.0e-6f * W) continue;

        float running = 0.0f;
        d[0] = 1.0f;
        int best = -1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float s = 0.0f;
            for (int i = 0; i < W; ++i) { const float diff = x[i] - x[i + tau]; s += diff * diff; }
            running += s;
            d[(size_t) tau] = running > 0.0f ? s * (float) tau / running : 1.0f;
        }
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (d[(size_t) tau] < 0.15f && d[(size_t) tau] <= d[(size_t) tau + 1]) { best = tau; break; }
        if (best < 0) continue;

        // interpolación parabólica
        const float a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
        const float denom = a - 2.0f * b + c;
        const float shift = std::abs (denom) > 1.0e-9f ? 0.5f * (a - c) / denom : 0.0f;
        pitch[(size_t) f] = (float) PitchAnalyzer::kModelRate / ((float) best + shift);
        conf[(size_t) f] = juce::jlimit (0.0f, 1.0f, 1.0f - b);
    }
}

bool PitchAnalyzer::runModel (const float* audio, int numSamples, std::vector<float>& pitch, std::vector<float>& conf)
{
#if AFINADOR_NO_ONNX
    runYin (audio, numSamples, pitch, conf);
    return true;
#else
    if (! modelLoaded)
    {
        runYin (audio, numSamples, pitch, conf);
        return true;
    }
    try
    {
        std::vector<float> input (audio, audio + numSamples);
        int64_t shape[2] = { 1, (int64_t) numSamples };
        float fmin = 65.0f, fmax = 1100.0f;

        std::array<Ort::Value, 3> inputs {
            Ort::Value::CreateTensor<float> (model->memory, input.data(), input.size(), shape, 2),
            Ort::Value::CreateTensor<float> (model->memory, &fmin, 1, nullptr, 0),
            Ort::Value::CreateTensor<float> (model->memory, &fmax, 1, nullptr, 0)
        };
        const char* inNames[] = { "audio", "fmin", "fmax" };
        const char* outNames[] = { "pitch", "confidence" };

        auto outputs = model->session->Run (Ort::RunOptions { nullptr }, inNames, inputs.data(), inputs.size(), outNames, 2);

        // El modelo entrega el tono en double y la confianza en float
        const auto n = (size_t) outputs[1].GetTensorTypeAndShapeInfo().GetElementCount();
        const auto pitchType = outputs[0].GetTensorTypeAndShapeInfo().GetElementType();
        pitch.resize (n);
        if (pitchType == ONNX_TENSOR_ELEMENT_DATA_TYPE_DOUBLE)
        {
            const double* p = outputs[0].GetTensorData<double>();
            for (size_t i = 0; i < n; ++i) pitch[i] = (float) p[i];
        }
        else
        {
            const float* p = outputs[0].GetTensorData<float>();
            std::copy_n (p, n, pitch.begin());
        }
        const float* c = outputs[1].GetTensorData<float>();
        conf.assign (c, c + n);

        // Igual que la referencia: en cuadros casi en silencio el modelo inventa tonos
        for (size_t f = 0; f < n; ++f)
        {
            const auto begin = f * (size_t) kHop;
            if (begin + (size_t) kHop > (size_t) numSamples)
                break;
            float peak = 0.0f;
            for (size_t i = begin; i < begin + (size_t) kHop; ++i)
                peak = std::max (peak, std::abs (audio[i]));
            if (peak < 1.0e-3f)
                conf[f] = 0.0f;
        }
        return true;
    }
    catch (const std::exception& e)
    {
        DBG ("Afinador: error del modelo: " << e.what());
        return false;
    }
#endif
}
