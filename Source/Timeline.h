#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

// Línea de tiempo de la canción, en cuadros de 16 ms medidos desde el inicio del proyecto
// del DAW. Mientras el DAW reproduce, el procesador guarda aquí el tono detectado, el
// tono corregido y el volumen de cada cuadro ("captura"). La vista gráfica dibuja las
// notas a partir de estos datos y, cuando el usuario mueve una nota, escribe la nota
// destino de esos cuadros en 'target', que el procesador usa en la siguiente reproducción.
//
// Todo son atómicos sueltos: el hilo de audio escribe la captura y lee 'target', y la
// interfaz hace lo contrario, sin bloqueos.
struct Timeline
{
    static constexpr double kFrameSeconds = 256.0 / 16000.0;      // igual que el detector
    static constexpr int kMaxFrames = (int) (25.0 * 60.0 / kFrameSeconds); // 25 minutos

    Timeline()
        : detected (new std::atomic<float>[kMaxFrames]),
          corrected (new std::atomic<float>[kMaxFrames]),
          level (new std::atomic<float>[kMaxFrames]),
          target (new std::atomic<float>[kMaxFrames])
    {
        clearCapture();
        clearTargets();
    }

    void clearCapture()
    {
        for (int i = 0; i < kMaxFrames; ++i)
        {
            detected[i].store (0.0f, std::memory_order_relaxed);
            corrected[i].store (0.0f, std::memory_order_relaxed);
            level[i].store (0.0f, std::memory_order_relaxed);
        }
        length.store (0);
        version.fetch_add (1);
    }

    void clearTargets()
    {
        for (int i = 0; i < kMaxFrames; ++i)
            target[i].store (0.0f, std::memory_order_relaxed);
        version.fetch_add (1);
    }

    static bool valid (int64_t f) noexcept { return f >= 0 && f < kMaxFrames; }

    // Hilo de audio
    void write (int64_t f, float det, float corr, float lvl) noexcept
    {
        if (! valid (f)) return;
        detected[f].store (det, std::memory_order_relaxed);
        corrected[f].store (corr, std::memory_order_relaxed);
        level[f].store (lvl, std::memory_order_relaxed);
        int len = length.load (std::memory_order_relaxed);
        while ((int) f + 1 > len && ! length.compare_exchange_weak (len, (int) f + 1)) {}
        version.fetch_add (1, std::memory_order_release);
    }

    float targetAt (int64_t f) const noexcept
    {
        return valid (f) ? target[f].load (std::memory_order_relaxed) : 0.0f;
    }

    void setTarget (int start, int end, float midi) noexcept
    {
        for (int i = juce::jmax (0, start); i < juce::jmin (end, kMaxFrames); ++i)
            target[i].store (midi, std::memory_order_relaxed);
        version.fetch_add (1);
    }

    std::unique_ptr<std::atomic<float>[]> detected, corrected, level, target;
    std::atomic<int> length { 0 };       // último cuadro capturado + 1
    std::atomic<uint32_t> version { 0 }; // cambia con cada escritura
};

// Nota corregida a mano: entre start y end (cuadros) la voz se lleva a 'midi'.
struct NoteEdit
{
    int start = 0, end = 0;
    float midi = 0.0f;
};

// Nota detectada en la captura (la calcula la interfaz).
struct DetectedNote
{
    int start = 0, end = 0;     // cuadros [start, end)
    int note = 0;               // nota de la escala más cercana (MIDI)
    float meanPitch = 0.0f;     // tono promedio cantado
    float target = 0.0f;        // nota final: 'note' o la que eligió el usuario
    bool edited = false;
};
