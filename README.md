# Afinador

Plugin VST3 gratuito y de código abierto para corregir la afinación de voces grabadas. Está pensado para trabajar sobre pistas (calidad antes que latencia) en Cubase y otros DAW de macOS.

**Estado:** versión 0.1, en pruebas.

## Cómo funciona

1. **Detección de tono:** [SwiftF0](https://github.com/lars76/swift-f0), una red neuronal pequeña (95 mil parámetros) que en nuestras pruebas con el conjunto *vocadito* acertó el 97,9 % de las notas y fue el detector más rápido. Si el modelo no carga, usa YIN como respaldo.
2. **Corrección:** lleva cada nota a la escala elegida, con velocidad de corrección, "humanizar" (las notas largas se corrigen más suave), conservación del vibrato y tolerancia en cents.
3. **Cambio de tono:** [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch), con preservación de formantes para que la voz no suene a "ardilla".

El plugin analiza medio segundo por adelantado, así que informa una latencia de unos 0,6 s al DAW. Cubase la compensa sola al reproducir pistas grabadas; no está pensado para cantar en vivo a través de él.

## Controles

| Control | Qué hace |
|---|---|
| Tonalidad / Escala | Notas válidas (cromática, mayor o menor) |
| Velocidad | Tiempo de corrección: 0 ms es el efecto robótico, 20–80 ms suena natural |
| Humanizar | Suaviza la corrección en notas sostenidas |
| Vibrato | Cuánto del vibrato original se conserva |
| Tolerancia | Desviación en cents que se deja sin corregir |
| Formantes | Ajusta el timbre de la voz (±12 semitonos) |
| Mezcla | Señal original vs. corregida |

## Instalación en macOS

1. Descarga `Afinador-macOS.zip` desde la última compilación en la pestaña **Actions** (artefacto *Afinador-macOS*) o desde **Releases**.
2. Copia `Afinador.vst3` a `~/Library/Audio/Plug-Ins/VST3/`.
3. Como el plugin no está notarizado por Apple, quita la marca de cuarentena en Terminal:
   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Afinador.vst3
   ```
4. En Cubase: **Studio > VST Plug-in Manager**, actualiza la lista y busca *Afinador* en la categoría *Pitch Shift*.

Funciona en Mac con Apple Silicon e Intel (binario universal, macOS 13.3 o superior).

## Compilar

Requisitos: CMake 3.24+ y Xcode.

```
cmake -B build -G Xcode
cmake --build build --config Release --target Afinador_VST3
```

Las dependencias (JUCE, Signalsmith, ONNX Runtime) se descargan solas. Para usar copias locales: `-DAFINADOR_JUCE_DIR=...`, `-DAFINADOR_SIGNALSMITH_DIR=...`, `-DAFINADOR_LINEAR_DIR=...`, `-DAFINADOR_ONNXRUNTIME_DIR=...`.

Con `-DAFINADOR_BUILD_TESTS=ON` se compila `afinador_render`, que procesa un WAV fuera de línea:

```
afinador_render /ruta/entrada.wav /ruta/salida.wav key=0 scale=1 retune=20
```

## Próximas etapas

- Editor gráfico de notas integrado con Cubase mediante ARA 2 (sin latencia, edición nota por nota).
- Transcripción de la letra con IA (Whisper local), editable y exportable a Cubase.
- Render neuronal de alta calidad para correcciones grandes.

## Licencia

AGPLv3, ver [LICENSE](LICENSE). Componentes de terceros en [THIRD_PARTY.md](THIRD_PARTY.md).
