# Componentes de terceros

| Componente | Uso | Licencia |
|---|---|---|
| [JUCE 8](https://github.com/juce-framework/JUCE) | Marco del plugin, interfaz, envoltorio VST3 | AGPLv3 (opción de código abierto) |
| [VST 3 SDK](https://github.com/steinbergmedia/vst3sdk) (incluido en JUCE) | Formato VST3 | MIT (desde la versión 3.8) |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) | Motor de cambio de tono con formantes | MIT |
| [Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) | Dependencia de Signalsmith Stretch | MIT |
| [ONNX Runtime](https://github.com/microsoft/onnxruntime) | Ejecuta el modelo detector de tono | MIT |
| [SwiftF0](https://github.com/lars76/swift-f0) (`Resources/swift_f0.onnx`) | Modelo neuronal de detección de tono | MIT, ver `Resources/LICENSE-swift-f0.txt` |

Algoritmo de respaldo YIN según A. de Cheveigné y H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", JASA 111(4), 2002.

VST es una marca registrada de Steinberg Media Technologies GmbH.
