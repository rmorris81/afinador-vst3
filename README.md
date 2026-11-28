# Afinador

Plugin VST3 gratuito y de código abierto para corregir la afinación de voces grabadas. Está pensado para trabajar sobre pistas (calidad antes que latencia) en Cubase y otros DAW de macOS.

**Estado:** versión 0.2, en pruebas.

## Cómo funciona

1. **Detección de tono:** [SwiftF0](https://github.com/lars76/swift-f0), una red neuronal pequeña (95 mil parámetros) que en nuestras pruebas con el conjunto *vocadito* acertó el 97,9 % de las notas y fue el detector más rápido. Si el modelo no carga, usa YIN como respaldo.
2. **Corrección:** lleva cada nota a la escala elegida, con velocidad de corrección, "humanizar" (las notas largas se corrigen más suave), conservación del vibrato y tolerancia en cents.
3. **Cambio de tono:** [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch), con preservación de formantes para que la voz no suene a "ardilla".

El plugin analiza medio segundo por adelantado, así que informa una latencia de unos 0,6 s al DAW. Cubase la compensa sola al reproducir pistas grabadas; no está pensado para cantar en vivo a través de él.

## La interfaz

Tres pestañas arriba, con deshacer/rehacer, presets y opciones a la derecha. A la izquierda, siempre visibles: velocidad, tolerancia, humanizar, tonalidad y escala.

- **Automático:** dial de afinación con la nota actual y su desvío en cents, curva de tono en vivo, vibrato y formantes.
- **Gráfico:** editor de notas. Mientras Cubase reproduce, Afinador dibuja la curva de tono sobre la forma de onda y la agrupa en notas. Arrastra una nota hacia arriba o abajo para cambiarla; el cambio se escucha en la siguiente pasada y se guarda con el proyecto. Doble clic la devuelve a automático, clic derecho da más opciones (octava, quitar cents). Con Opción (Alt) se mueve en cents. Rueda: desplazar; Cmd + rueda: zoom; Mayús + rueda: subir o bajar. El botón de imán elige si las notas se ajustan a la escala, al semitono o quedan libres. Hay una franja reservada para la letra.
- **Avanzado:** umbral de voz del detector, vibrato, formantes, mezcla, estado del plugin y ayuda.

Barra inferior: **Corrección** (encender/apagar para comparar), **Detectar tonalidad** (analiza lo capturado), **Restablecer notas**, mezcla y volumen de salida.

## Controles

| Control | Qué hace |
|---|---|
| Tonalidad / Escala | Notas válidas (cromática, mayor, menor, pentatónicas o blues) |
| Velocidad | Tiempo de corrección: 0 ms es el efecto robótico, 20–80 ms suena natural |
| Tolerancia | Desviación en cents que se deja sin corregir |
| Humanizar | Suaviza la corrección en notas sostenidas |
| Vibrato | Cuánto del vibrato original se conserva |
| Formantes | Ajusta el timbre de la voz (±12 semitonos) |
| Umbral de voz | Confianza mínima del detector para corregir (súbelo si corrige respiraciones) |
| Mezcla | Señal original vs. corregida |
| Salida | Volumen final (−24 a +12 dB) |

## Instalación en macOS

1. Descarga `Afinador-macOS.zip` de la versión más reciente en [Releases](https://github.com/rmorris81/afinador-vst3/releases) y ábrelo (doble clic).
2. Cierra Cubase. Copia `Afinador.vst3` a la carpeta `/Library/Audio/Plug-Ins/VST3/` (en Finder: menú **Ir > Ir a la carpeta…** y pega esa ruta). Si ya había una versión anterior, reemplázala.
3. Como el plugin no está notarizado por Apple, quita la marca de cuarentena en Terminal (pide tu contraseña):
   ```
   sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Afinador.vst3
   ```
4. Abre Cubase. Si no aparece, ve a **Studio > VST Plug-in Manager** y actualiza la lista; está en la categoría *Pitch Shift*.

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

- Integración ARA 2 con Cubase (ver las notas sin tener que reproducir primero, sin latencia).
- Transcripción de la letra con IA (Whisper local), editable y exportable a Cubase.
- Render neuronal de alta calidad para correcciones grandes.

## Licencia

AGPLv3, ver [LICENSE](LICENSE). Componentes de terceros en [THIRD_PARTY.md](THIRD_PARTY.md).
