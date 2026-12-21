cmake_minimum_required(VERSION 3.22)

# macOS: universal binaries. (APPLE is not defined before project(), so test the host here.)
# One architecture only (faster): -DCMAKE_OSX_ARCHITECTURES=arm64
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Apple Silicon and Intel")
endif()

# Windows / MSVC: static C++ runtime, so Anode.vst3 and Anode.exe need no VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "MSVC runtime library")

project(Anode VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(ANODE_BUILD_PLUGIN     "Build the AU / VST3 / Standalone targets (needs JUCE 8)" ON)
option(ANODE_BUILD_TESTS      "Build the headless DSP tests and the CPU benchmark" ON)
option(ANODE_COPY_AFTER_BUILD "Copy the plug-ins into the user's plug-in folders after building (JUCE COPY_PLUGIN_AFTER_BUILD)" OFF)
set(ANODE_JUCE_GIT_TAG "8.0.18-security" CACHE STRING "JUCE tag fetched when no local JUCE is given")

if(MSVC)
    # NOMINMAX: no min/max macros from <windows.h>; _USE_MATH_DEFINES: M_PI etc. if a header wants them.
    add_compile_definitions(NOMINMAX _USE_MATH_DEFINES)
    # /utf-8: the sources contain UTF-8 (UI arrows, comments); /bigobj: JUCE's large translation units.
    add_compile_options(/utf-8 /bigobj)
endif()

# --- JUCE-independent, header-only DSP core ------------------------------------------------------
add_library(anode_dsp INTERFACE)
target_include_directories(anode_dsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)
target_compile_features(anode_dsp INTERFACE cxx_std_17)

if(ANODE_BUILD_TESTS)
    enable_testing()

    add_executable(dsp_tests tests/dsp_tests.cpp)
    target_link_libraries(dsp_tests PRIVATE anode_dsp)
    if(MSVC)
        target_compile_options(dsp_tests PRIVATE /O2 /W3)
    else()
        target_compile_options(dsp_tests PRIVATE -O2 -Wall -Wextra -Wshadow)
    endif()
    add_test(NAME dsp_tests COMMAND dsp_tests ${CMAKE_CURRENT_SOURCE_DIR}/results)

    add_executable(bench_cpu tests/bench_cpu.cpp)
    target_link_libraries(bench_cpu PRIVATE anode_dsp)
    if(MSVC)
        target_compile_options(bench_cpu PRIVATE /O2 /W3)
    else()
        target_compile_options(bench_cpu PRIVATE -O3 -Wall -Wextra)
    endif()
endif()

# --- Plug-in -------------------------------------------------------------------------------------
if(ANODE_BUILD_PLUGIN)
    include(FetchContent)

    # Default (and CI): shallow clone of the official JUCE repository at ANODE_JUCE_GIT_TAG.
    # Offline / local cache: -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE uses that checkout instead.
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${ANODE_JUCE_GIT_TAG}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)

    if(APPLE)
        set(ANODE_FORMATS AU VST3 Standalone)
    else() # Windows (and other non-Apple hosts): no AU
        set(ANODE_FORMATS VST3 Standalone)
    endif()

    juce_add_plugin(Anode
        COMPANY_NAME                "Ozda"
        BUNDLE_ID                   com.ozda.anode
        PLUGIN_MANUFACTURER_CODE    Ozda
        PLUGIN_CODE                 Ande
        FORMATS                     ${ANODE_FORMATS}
        PRODUCT_NAME                "Anode"
        DESCRIPTION                 "Hybrid wavetable synthesizer - powered by thermion dsp"
        IS_SYNTH                    TRUE
        NEEDS_MIDI_INPUT            TRUE
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES             Instrument Synth
        AU_MAIN_TYPE                kAudioUnitType_MusicDevice
        COPY_PLUGIN_AFTER_BUILD     ${ANODE_COPY_AFTER_BUILD})

    target_sources(Anode PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/ui/AnodeLookAndFeel.cpp
        src/plugin/ui/Panels.cpp)

    target_include_directories(Anode PRIVATE src/plugin)

    target_compile_definitions(Anode PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(Anode
        PRIVATE
            anode_dsp
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Ad-hoc signature over the whole bundle (the linker only signs the binary, which leaves the
    # bundle unsealed: `codesign -v` rejects it). Not a Developer ID: Gatekeeper still warns on
    # other Macs. ANODE_COPY_AFTER_BUILD=ON copies the bundle before this step runs; to install a
    # signed copy, copy it from build/Anode_artefacts/Release/ instead.
    if(APPLE)
        foreach(format IN LISTS ANODE_FORMATS)
            add_custom_command(TARGET Anode_${format} POST_BUILD
                COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:Anode_${format}>"
                VERBATIM)
        endforeach()
    endif()
endif()

# --- Off-screen editor snapshot (docs/screenshot.png) --------------------------------------------
if(ANODE_BUILD_PLUGIN AND ANODE_BUILD_TESTS)
    juce_add_gui_app(ui_snapshot PRODUCT_NAME "AnodeUiSnapshot")
    target_sources(ui_snapshot PRIVATE
        tests/ui_snapshot.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/ui/AnodeLookAndFeel.cpp
        src/plugin/ui/Panels.cpp)
    target_include_directories(ui_snapshot PRIVATE src/plugin)
    target_compile_definitions(ui_snapshot PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Anode" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1)
    target_link_libraries(ui_snapshot PRIVATE anode_dsp juce::juce_audio_utils juce::juce_audio_processors
        juce::juce_recommended_config_flags)

    # offline demo renders (docs/demos): the real processor, fixed MIDI phrases, 48 kHz / 24-bit WAV
    juce_add_console_app(anode_render_demo PRODUCT_NAME "anode_render_demo")
    target_sources(anode_render_demo PRIVATE
        tools/render_demo.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/ui/AnodeLookAndFeel.cpp
        src/plugin/ui/Panels.cpp)
    target_include_directories(anode_render_demo PRIVATE src/plugin)
    target_compile_definitions(anode_render_demo PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Anode" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1)
    target_link_libraries(anode_render_demo PRIVATE anode_dsp juce::juce_audio_utils juce::juce_audio_processors
        juce::juce_recommended_config_flags)

    # processor-level tests: preset audit, preset switching, state round trip, async import
    juce_add_console_app(plugin_tests PRODUCT_NAME "AnodePluginTests")
    target_sources(plugin_tests PRIVATE
        tests/plugin_tests.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/ui/AnodeLookAndFeel.cpp
        src/plugin/ui/Panels.cpp)
    target_include_directories(plugin_tests PRIVATE src/plugin)
    target_compile_definitions(plugin_tests PRIVATE
        ANODE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Anode" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1)
    target_link_libraries(plugin_tests PRIVATE anode_dsp juce::juce_audio_utils juce::juce_audio_processors
        juce::juce_recommended_config_flags)
endif()
