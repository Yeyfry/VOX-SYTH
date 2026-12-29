cmake_minimum_required (VERSION 3.25)
file (READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" VOX_VERSION)
string (STRIP "${VOX_VERSION}" VOX_VERSION)

set (CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "macOS mínimo")
set (CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Binario universal en macOS")
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")      # Windows: nada que instalar aparte
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set (CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set (CMAKE_CONFIGURATION_TYPES "Release;Debug" CACHE STRING "" FORCE)
if (CMAKE_BUILD_TYPE AND NOT CMAKE_BUILD_TYPE MATCHES "^(Release|Debug)$")
    message (FATAL_ERROR "Usa Release o Debug: VSTGUI cambia sus clases en las demás configuraciones")
endif()
project (VOX_SYTH VERSION ${VOX_VERSION} LANGUAGES C CXX DESCRIPTION "VOX-SYTH, vocoder armónico robótico de THE HEADQUARTERS")
if (APPLE)
    enable_language (OBJC OBJCXX)
endif()
set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_CXX_EXTENSIONS OFF)
set (CMAKE_POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------- VST3 SDK oficial (licencia MIT)
set (VST3_SDK_TAG "v3.8.1_build_84" CACHE STRING "Versión del VST3 SDK")
set (VST3_SDK_DIR "" CACHE PATH "Carpeta de un VST3 SDK ya descargado; vacío = se descarga solo")
option (VOX_VALIDATE "Pasa el validator oficial de Steinberg al terminar de compilar" OFF)
set (SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set (SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set (SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)             # VSTGUI se añade abajo, sin su parte de ejemplos
set (SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set (SMTG_RUN_VST_VALIDATOR ${VOX_VALIDATE} CACHE BOOL "" FORCE)
set (SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)
set (SMTG_ENABLE_AUV2_BUILDS OFF CACHE BOOL "" FORCE)
if (VST3_SDK_DIR STREQUAL "")
    include (FetchContent)
    FetchContent_Declare (vst3sdk GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git GIT_TAG ${VST3_SDK_TAG} GIT_SHALLOW ON
        GIT_SUBMODULES base cmake pluginterfaces public.sdk vstgui4 EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable (vst3sdk)
else()
    add_subdirectory ("${VST3_SDK_DIR}" vst3sdk EXCLUDE_FROM_ALL)
endif()

set (sdk_root "${VST3_SDK_DIR}")
if (sdk_root STREQUAL "")
    set (sdk_root "${vst3sdk_SOURCE_DIR}")
endif()
# VSTGUI (ventana, ratón, menús, arrastrar archivos) y su puente con VST3
set (VSTGUI_STANDALONE OFF CACHE BOOL "" FORCE)
set (VSTGUI_TOOLS OFF CACHE BOOL "" FORCE)
set (VSTGUI_DISABLE_UNITTESTS ON CACHE BOOL "" FORCE)
set (VSTGUI_ENABLE_DEPRECATED_METHODS OFF CACHE BOOL "" FORCE)
add_subdirectory ("${sdk_root}/vstgui4/vstgui" vstgui EXCLUDE_FROM_ALL)
add_library (vox_window STATIC "${sdk_root}/public.sdk/source/vst/vstguieditor.cpp")
target_include_directories (vox_window PUBLIC "${sdk_root}" "${sdk_root}/vstgui4")
target_compile_definitions (vox_window PUBLIC VSTGUI_ENABLE_DEPRECATED_METHODS=0)
target_link_libraries (vox_window PUBLIC vstgui sdk base)
if (UNIX AND NOT APPLE)
    target_sources (vox_window PRIVATE src/gui/RunLoop.cpp)              # en lugar del puente del SDK (ver el archivo)
    # VSTGUI cierra la conexión X11 al cerrar la última ventana sin avisar a cairo; si la siguiente conexión cae en la misma dirección
    # de memoria, cairo usa la vieja y el host se cierra. Se compila una copia de ese archivo que suelta antes el dispositivo de cairo.
    set (x11 "${sdk_root}/vstgui4/vstgui/lib/platform/linux")
    file (READ "${x11}/x11platform.cpp" code)
    string (REPLACE "			xcb_disconnect (xcbConnection);" "			releaseCairoDevice (xcbConnection);\n			xcb_disconnect (xcbConnection);" patched "${code}")
    if (patched STREQUAL code)
        message (WARNING "x11platform.cpp cambió: revisa el arreglo de cairo")
    endif()
    file (READ cmake/release_cairo_device.h helper)
    file (CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/x11platform_patched.cpp" CONTENT "${helper}\n${patched}" @ONLY)
    get_target_property (vstgui_files vstgui SOURCES)
    list (FILTER vstgui_files EXCLUDE REGEX "x11platform\\.cpp$")
    set_target_properties (vstgui PROPERTIES SOURCES "${vstgui_files}")
    target_sources (vstgui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/x11platform_patched.cpp")
    target_include_directories (vstgui PRIVATE "${x11}")
endif()

# ---------------------------------------------------------------- Avisos y optimización de nuestro código
add_library (vox_flags INTERFACE)
if (MSVC)
    target_compile_options (vox_flags INTERFACE /W4 /wd4100 /wd4127 /wd4244 /wd4245 /wd4267 /wd4305 /wd4458 /wd4457 /wd4456 /wd4702 /utf-8 /fp:fast $<$<CONFIG:Release>:/O2>)
    target_compile_definitions (vox_flags INTERFACE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    # finite-math apagado a propósito: hay que poder detectar NaN en estados y archivos dañados
    target_compile_options (vox_flags INTERFACE -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation $<$<CONFIG:Release>:-O3> -fno-math-errno -fno-trapping-math)
endif()

# ---------------------------------------------------------------- DSP: no depende del SDK, se prueba solo
add_library (vox_dsp STATIC
    src/dsp/AnalysisJob.cpp src/dsp/ChordAnalyzer.cpp src/dsp/Chords.cpp src/dsp/Engine.cpp
    src/dsp/FormantGlue.cpp src/dsp/RobotVocoder.cpp src/dsp/VoiceEngine.cpp)
find_package (Threads REQUIRED)
target_link_libraries (vox_dsp PUBLIC Threads::Threads PRIVATE vox_flags)

add_executable (vox_tests tests/tests.cpp)
target_link_libraries (vox_tests PRIVATE vox_dsp vox_flags)

# ---------------------------------------------------------------- Imágenes y letras dentro del binario
set (assets)
foreach (pair "bg_a|bg_a.jpg" "bg_b|bg_b.jpg" "mode_a|mode_a.jpg" "mode_b|mode_b.jpg" "font_regular|VoxPanel-Regular.ttf" "font_medium|VoxPanel-Medium.ttf")
    string (REPLACE "|" ";" pair "${pair}")
    list (GET pair 0 name)
    list (GET pair 1 file)
    set (out "${CMAKE_CURRENT_BINARY_DIR}/assets/${name}.cpp")
    add_custom_command (OUTPUT "${out}" DEPENDS "resources/${file}" cmake/embed.cmake
        COMMAND ${CMAKE_COMMAND} "-DIN=${CMAKE_CURRENT_SOURCE_DIR}/resources/${file}" "-DOUT=${out}" "-DNAME=${name}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake")
    list (APPEND assets "${out}")
endforeach()
# Biblioteca propia: Xcode no admite que dos objetivos compartan archivos generados
add_library (vox_assets STATIC ${assets})

# ---------------------------------------------------------------- Plugin
set (plugin_sources
    src/plugin/Plugin.cpp src/plugin/Plugin.h src/plugin/Params.cpp src/plugin/Params.h src/plugin/factory.cpp src/plugin/version.h
    src/gui/Editor.cpp src/gui/Editor.h src/gui/Panel.cpp src/gui/Panel.h src/gui/Skin.cpp src/gui/Skin.h src/gui/Scope.h
    "${sdk_root}/public.sdk/source/vst/vstsinglecomponenteffect.cpp")

list (APPEND CMAKE_MODULE_PATH "${sdk_root}/cmake/modules")
include (SMTG_VST3_SDK)
set (public_sdk_SOURCE_DIR "${sdk_root}/public.sdk")          # de aquí toma el SDK el punto de entrada de cada sistema
smtg_add_vst3plugin (VOX-SYTH ${plugin_sources})
target_link_libraries (VOX-SYTH PRIVATE vox_window vox_assets vox_dsp vox_flags)
target_compile_definitions (VOX-SYTH PRIVATE VOX_VERSION="${VOX_VERSION}")
if (SMTG_MAC)
    smtg_target_set_bundle (VOX-SYTH BUNDLE_IDENTIFIER "com.theheadquarters.voxsyth" COMPANY_NAME "THE HEADQUARTERS")
elseif (SMTG_WIN)
    configure_file (installer/windows/plugin.rc.in "${CMAKE_CURRENT_BINARY_DIR}/plugin.rc" @ONLY)
    target_sources (VOX-SYTH PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/plugin.rc")
endif()

# ---------------------------------------------------------------- Pruebas del plugin entero y capturas de la interfaz
add_executable (vox_panel tests/panel.cpp "${sdk_root}/public.sdk/source/common/memorystream.cpp" ${plugin_sources})
target_link_libraries (vox_panel PRIVATE vox_window sdk_hosting vox_assets vox_dsp vox_flags)
target_compile_definitions (vox_panel PRIVATE VOX_VERSION="${VOX_VERSION}")

# El validator de Steinberg vive en una subcarpeta del SDK; Visual Studio solo encuentra por nombre los objetivos de la raíz
add_custom_target (vox_validator)
add_dependencies (vox_validator validator)
