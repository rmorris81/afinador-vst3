#pragma once

#include <array>
#include <cmath>

// Lógica de corrección cuadro a cuadro (16 ms), portada del prototipo en Python
// (prototipo-python/corregir.py): elige la nota de la escala, aplica la velocidad
// de corrección, humanizar, tolerancia y vibrato, y entra/sale con fundidos para
// no producir clics en respiraciones y consonantes.
struct CorrectorSettings
{
    int key = 0;                  // 0 = Do ... 11 = Si
    int scale = 0;                // ver kScaleNames
    float retuneMs = 15.0f;       // 0 = instantáneo (efecto robótico)
    float humanize = 0.0f;        // 0..1: más lento en notas sostenidas
    float vibrato = 1.0f;         // 0..1: cuánto del vibrato natural se conserva
    float toleranceCents = 0.0f;  // desvíos menores a esto no se corrigen
    float confidenceThreshold = 0.8f;
};

class Corrector
{
public:
    void reset()
    {
        deviation = 0.0f; gain = 0.0f; smoothMidi = 0.0f; sustain = 0.0f;
        lastNote = -1; unvoicedFrames = 1000;
    }

    // Devuelve el desplazamiento en semitonos para este cuadro.
    // forcedTarget > 0: nota elegida a mano en la vista gráfica (MIDI, puede tener cents).
    float process (float hz, float confidence, const CorrectorSettings& s, float dt, float forcedTarget = 0.0f)
    {
        const bool voiced = hz > 40.0f && confidence >= s.confidenceThreshold;
        lastDetectedMidi = voiced ? hzToMidi (hz) : 0.0f;

        if (voiced)
        {
            unvoicedFrames = 0;
            const float midi = hzToMidi (hz);
            // pitch suavizado: separa la nota "de fondo" del vibrato (~5-7 Hz)
            const float aSmooth = 1.0f - std::exp (-dt / 0.09f);
            smoothMidi = (gain < 0.05f) ? midi : smoothMidi + aSmooth * (midi - smoothMidi);

            const float reference = s.vibrato * smoothMidi + (1.0f - s.vibrato) * midi;
            const bool forced = forcedTarget > 0.0f;
            const int note = forced ? (int) std::lround (forcedTarget * 100.0f) : nearestNote (reference, s) * 100;
            sustain = (note == lastNote) ? sustain + dt : 0.0f;
            lastNote = note;
            targetMidi = forced ? forcedTarget : (float) (note / 100);

            float wanted = targetMidi - reference;
            if (! forced && std::abs (wanted) * 100.0f < s.toleranceCents)
                wanted = 0.0f;

            const float tau = s.retuneMs * 0.001f * (1.0f + 4.0f * s.humanize * std::fmin (sustain / 0.5f, 1.0f));
            const float a = tau <= 1.0e-4f ? 1.0f : 1.0f - std::exp (-dt / tau);
            deviation += a * (wanted - deviation);
        }
        else
        {
            ++unvoicedFrames;
            sustain = 0.0f;
        }

        // Mantener la corrección en huecos cortos (< 80 ms); después, fundido a cero
        const bool active = voiced || unvoicedFrames * dt < 0.08f;
        const float aGain = 1.0f - std::exp (-dt / 0.03f);
        gain += aGain * ((active ? 1.0f : 0.0f) - gain);
        if (gain < 1.0e-3f && ! active)
            deviation = 0.0f;

        lastShift = deviation * gain;
        return lastShift;
    }

    float lastDetectedMidi = 0.0f;  // 0 si no hay voz
    float targetMidi = 0.0f;
    float lastShift = 0.0f;

    static float hzToMidi (float hz) { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }

    static constexpr int kNumScales = 6;
    static const std::array<bool, 12>& scaleMask (int scale)
    {
        static constexpr std::array<std::array<bool, 12>, kNumScales> scales {{
            {{ 1,1,1,1,1,1,1,1,1,1,1,1 }},   // cromática
            {{ 1,0,1,0,1,1,0,1,0,1,0,1 }},   // mayor
            {{ 1,0,1,1,0,1,0,1,1,0,1,0 }},   // menor natural
            {{ 1,0,1,0,1,0,0,1,0,1,0,0 }},   // pentatónica mayor
            {{ 1,0,0,1,0,1,0,1,0,0,1,0 }},   // pentatónica menor
            {{ 1,0,0,1,0,1,1,1,0,0,1,0 }},   // blues
        }};
        return scales[(size_t) (scale < 0 || scale >= kNumScales ? 0 : scale)];
    }

    static bool inScale (int midi, int key, int scale)
    {
        return scaleMask (scale)[(size_t) (((midi - key) % 12 + 12) % 12)];
    }

    static int nearestNote (float midi, int key, int scale)
    {
        CorrectorSettings s; s.key = key; s.scale = scale;
        return nearestNote (midi, s);
    }

private:
    static int nearestNote (float midi, const CorrectorSettings& s)
    {
        const auto& sc = scaleMask (s.scale);
        const int base = (int) std::floor (midi);
        int best = base;
        float bestDist = 1.0e9f;
        for (int m = base - 2; m <= base + 3; ++m)
        {
            const int pc = ((m - s.key) % 12 + 12) % 12;
            if (! sc[(size_t) pc]) continue;
            const float d = std::abs ((float) m - midi);
            if (d < bestDist) { bestDist = d; best = m; }
        }
        return best;
    }

    float deviation = 0.0f, gain = 0.0f, smoothMidi = 0.0f, sustain = 0.0f;
    int lastNote = -1, unvoicedFrames = 1000;
};
