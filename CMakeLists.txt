cmake_minimum_required(VERSION 3.24)

if(APPLE)
    # ONNX Runtime 1.20 requiere macOS 13.3 o superior
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "macOS mínimo")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Binario universal")
    endif()
endif()

project(Afinador VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# ---------- Dependencias ----------
# Se pueden apuntar a copias locales con -DAFINADOR_JUCE_DIR=..., etc.
set(AFINADOR_JUCE_DIR "" CACHE PATH "Copia local de JUCE (opcional)")
set(AFINADOR_SIGNALSMITH_DIR "" CACHE PATH "Copia local de signalsmith-stretch (opcional)")
set(AFINADOR_LINEAR_DIR "" CACHE PATH "Copia local de signalsmith linear (opcional)")

if(AFINADOR_JUCE_DIR)
    add_subdirectory(${AFINADOR_JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.12
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

if(AFINADOR_LINEAR_DIR)
    add_subdirectory(${AFINADOR_LINEAR_DIR} signalsmith-linear EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(signalsmith-linear
        GIT_REPOSITORY https://github.com/Signalsmith-Audio/linear.git
        GIT_TAG 7bb1c8f36794d6980080ce817c91f8da8fe56a66)
    FetchContent_MakeAvailable(signalsmith-linear)
endif()

if(AFINADOR_SIGNALSMITH_DIR)
    add_subdirectory(${AFINADOR_SIGNALSMITH_DIR} signalsmith-stretch EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(signalsmith-stretch
        GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
        GIT_TAG 88061fd4eda56a2353c5d65c74aa3f4ccf76f9da)
    FetchContent_MakeAvailable(signalsmith-stretch)
endif()

include(cmake/onnxruntime.cmake)

# ---------- Plugin ----------
juce_add_plugin(Afinador
    COMPANY_NAME "Afinador"
    BUNDLE_ID "io.github.rmorris81.afinador"
    PLUGIN_MANUFACTURER_CODE Afnd
    PLUGIN_CODE Afn1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Afinador"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Pitch Shift
    VST3_AUTO_MANIFEST FALSE)

juce_add_binary_data(AfinadorData SOURCES Resources/swift_f0.onnx)

target_sources(Afinador PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PitchAnalyzer.cpp
    Source/LookAndFeel.cpp
    Source/Widgets.cpp
    Source/GraphView.cpp)

target_compile_definitions(Afinador PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Afinador
    PRIVATE
        AfinadorData
        signalsmith-stretch
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

afinador_link_onnxruntime(Afinador)

# ---------- Prueba fuera de línea (opcional) ----------
option(AFINADOR_BUILD_TESTS "Compilar la herramienta de prueba afinador_render" OFF)
if(AFINADOR_BUILD_TESTS)
    juce_add_console_app(afinador_render PRODUCT_NAME "afinador_render")
    target_sources(afinador_render PRIVATE tests/render.cpp)
    target_compile_definitions(afinador_render PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(afinador_render PRIVATE Afinador juce::juce_audio_formats juce::juce_audio_utils)
    if(AFINADOR_ORT_LIB)
        set_target_properties(afinador_render PROPERTIES BUILD_RPATH "${AFINADOR_ONNXRUNTIME_DIR}/lib")
    endif()

    # Capturas de pantalla de la interfaz
    juce_add_console_app(afinador_snapshot PRODUCT_NAME "afinador_snapshot")
    target_sources(afinador_snapshot PRIVATE tests/snapshot.cpp)
    target_compile_definitions(afinador_snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(afinador_snapshot PRIVATE Afinador signalsmith-stretch juce::juce_audio_formats juce::juce_audio_utils)
    if(AFINADOR_ORT_LIB)
        set_target_properties(afinador_snapshot PROPERTIES BUILD_RPATH "${AFINADOR_ONNXRUNTIME_DIR}/lib")
    endif()
endif()
