# ONNX Runtime (MIT) para correr el detector de tono SwiftF0.
# - AFINADOR_ONNXRUNTIME_DIR: carpeta con include/ y lib/ (opcional)
# - En macOS, si no se indica, se descarga la versión universal2 oficial.
# - Sin ONNX Runtime el plugin compila igual, pero sin detector (solo para pruebas).

set(AFINADOR_ORT_VERSION "1.20.1")
set(AFINADOR_ONNXRUNTIME_DIR "" CACHE PATH "Carpeta de ONNX Runtime (include/ y lib/)")

if(NOT AFINADOR_ONNXRUNTIME_DIR AND APPLE)
    FetchContent_Declare(onnxruntime_bin
        URL https://github.com/microsoft/onnxruntime/releases/download/v${AFINADOR_ORT_VERSION}/onnxruntime-osx-universal2-${AFINADOR_ORT_VERSION}.tgz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(onnxruntime_bin)
    set(AFINADOR_ONNXRUNTIME_DIR "${onnxruntime_bin_SOURCE_DIR}")
endif()

if(AFINADOR_ONNXRUNTIME_DIR)
    if(APPLE)
        set(_ort_lib "${AFINADOR_ONNXRUNTIME_DIR}/lib/libonnxruntime.${AFINADOR_ORT_VERSION}.dylib")
    elseif(WIN32)
        set(_ort_lib "${AFINADOR_ONNXRUNTIME_DIR}/lib/onnxruntime.lib")
    else()
        set(_ort_lib "${AFINADOR_ONNXRUNTIME_DIR}/lib/libonnxruntime.so")
    endif()
    if(NOT EXISTS "${_ort_lib}")
        message(FATAL_ERROR "No encontré ONNX Runtime en ${_ort_lib}")
    endif()
    set(AFINADOR_ORT_LIB "${_ort_lib}")
    message(STATUS "Afinador: ONNX Runtime en ${AFINADOR_ONNXRUNTIME_DIR}")
else()
    message(WARNING "Afinador: compilando SIN ONNX Runtime (el detector de tono queda desactivado)")
endif()

function(afinador_link_onnxruntime target)
    if(NOT AFINADOR_ORT_LIB)
        target_compile_definitions(${target} PRIVATE AFINADOR_NO_ONNX=1)
        return()
    endif()
    target_include_directories(${target} PRIVATE "${AFINADOR_ONNXRUNTIME_DIR}/include")
    target_link_libraries(${target} PRIVATE "${AFINADOR_ORT_LIB}")

    foreach(fmt VST3 Standalone)
        set(t ${target}_${fmt})
        if(NOT TARGET ${t})
            continue()
        endif()
        if(APPLE)
            # La librería viaja dentro del bundle: Contents/Frameworks
            set_target_properties(${t} PROPERTIES
                BUILD_WITH_INSTALL_RPATH TRUE
                INSTALL_RPATH "@loader_path/../Frameworks")
            add_custom_command(TARGET ${t} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:${t}>/Frameworks"
                COMMAND ${CMAKE_COMMAND} -E copy "${AFINADOR_ORT_LIB}" "$<TARGET_BUNDLE_CONTENT_DIR:${t}>/Frameworks/"
                VERBATIM)
        elseif(UNIX)
            set_target_properties(${t} PROPERTIES BUILD_RPATH "${AFINADOR_ONNXRUNTIME_DIR}/lib")
        endif()
    endforeach()
endfunction()
