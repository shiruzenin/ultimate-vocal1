# =============================================================================
#  ULTIMATE VOCAL - Melodic Edition  (JUCE 8 / CMake)
#
#  Windows (recommended):  double-click build_windows.bat
#  Manual:                 cmake -B build -G "Visual Studio 17 2022" -A x64
#                          cmake --build build --config Release
#  Result:                 build/UltimateVocal_artefacts/Release/VST3/Ultimate Vocal.vst3
#
#  JUCE is downloaded automatically (git) unless -DUV_JUCE_PATH=<path> is given.
# =============================================================================
cmake_minimum_required(VERSION 3.22)
project(ULTIMATE_VOCAL VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static MSVC runtime: the .vst3 runs on any Windows PC without the VC++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(UV_JUCE_PATH "" CACHE PATH "Path to an existing JUCE checkout (optional)")
set(UV_JUCE_TAG "8.0.15" CACHE STRING "JUCE version downloaded when UV_JUCE_PATH is empty")
option(UV_BUILD_TESTS "Build the DSP test suites (pure C++, fast)" ON)
option(UV_BUILD_HOST_TEST "Build the plugin host test (processor + editor + VST3 loading)" OFF)
option(UV_BUILD_STANDALONE "Also build a standalone application" ON)

if(UV_JUCE_PATH)
    add_subdirectory(${UV_JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${UV_JUCE_TAG}
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(UV_FORMATS VST3)
if(UV_BUILD_STANDALONE AND WIN32)
    list(APPEND UV_FORMATS Standalone)
endif()

juce_add_plugin(UltimateVocal
    COMPANY_NAME            "UV Audio"
    COMPANY_WEBSITE         ""
    PRODUCT_NAME            "Ultimate Vocal"
    VERSION                 1.1.0
    PLUGIN_MANUFACTURER_CODE Uvau
    PLUGIN_CODE             Uvme
    DESCRIPTION             "Ultimate Vocal - Melodic Edition: auto-tune + full vocal chain"
    IS_SYNTH                FALSE
    NEEDS_MIDI_INPUT        TRUE
    NEEDS_MIDI_OUTPUT       FALSE
    IS_MIDI_EFFECT          FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES         Fx "Pitch Shift"
    FORMATS                 ${UV_FORMATS})

set(UV_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/Presets.cpp
    Source/gui/EqGraph.cpp)

target_sources(UltimateVocal PRIVATE ${UV_SOURCES})
target_include_directories(UltimateVocal PRIVATE Source)

set(UV_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0
    JUCE_REPORT_APP_USAGE=0)
if(UNIX AND NOT APPLE)
    # headless Linux build used for automated testing
    list(APPEND UV_DEFINITIONS JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_ALSA=0 JUCE_JACK=0)
endif()
target_compile_definitions(UltimateVocal PUBLIC ${UV_DEFINITIONS})

target_link_libraries(UltimateVocal
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(UltimateVocal PRIVATE /fp:fast /MP)
endif()

# -----------------------------------------------------------------------------
#  Tests
# -----------------------------------------------------------------------------
if(UV_BUILD_TESTS)
    # 1) pure DSP test suite (no JUCE)
    add_executable(uv_dsp_tests tests/dsp_tests.cpp)
    target_include_directories(uv_dsp_tests PRIVATE Source)
    add_executable(uv_samplerate_tests tests/samplerate_tests.cpp)
    target_include_directories(uv_samplerate_tests PRIVATE Source)

endif()

if(UV_BUILD_HOST_TEST)
    # 2) plugin host test: processor + editor + presets + state, and loading
    #    the compiled VST3 bundle through JUCE's VST3 hosting code
    juce_add_console_app(uv_host_test PRODUCT_NAME "uv_host_test")
    target_sources(uv_host_test PRIVATE tests/host_test.cpp ${UV_SOURCES})
    target_include_directories(uv_host_test PRIVATE Source)
    target_compile_definitions(uv_host_test PRIVATE ${UV_DEFINITIONS} JUCE_PLUGINHOST_VST3=1
        JucePlugin_Name="Ultimate Vocal" UV_HOST_TEST=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(uv_host_test PRIVATE juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_dependencies(uv_host_test UltimateVocal_VST3)
    get_target_property(UV_VST3_ARTEFACT UltimateVocal_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    target_compile_definitions(uv_host_test PRIVATE UV_VST3_PATH="${UV_VST3_ARTEFACT}")
endif()
