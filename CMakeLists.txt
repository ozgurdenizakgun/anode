cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Apple Silicon only (v1.1 is not built or tested for x86_64)")

project(Anode VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(ANODE_BUILD_PLUGIN     "Build the AU / VST3 / Standalone targets (needs JUCE 8)" ON)
option(ANODE_BUILD_TESTS      "Build the headless DSP tests and the CPU benchmark" ON)
option(ANODE_COPY_AFTER_BUILD "Copy AU / VST3 into ~/Library/Audio/Plug-Ins after building" OFF)

# --- JUCE-independent, header-only DSP core ------------------------------------------------------
add_library(anode_dsp INTERFACE)
target_include_directories(anode_dsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)
target_compile_features(anode_dsp INTERFACE cxx_std_17)

if(ANODE_BUILD_TESTS)
    enable_testing()

    add_executable(dsp_tests tests/dsp_tests.cpp)
    target_link_libraries(dsp_tests PRIVATE anode_dsp)
    target_compile_options(dsp_tests PRIVATE -O2 -Wall -Wextra -Wshadow)
    add_test(NAME dsp_tests COMMAND dsp_tests ${CMAKE_CURRENT_SOURCE_DIR}/results)

    add_executable(bench_cpu tests/bench_cpu.cpp)
    target_link_libraries(bench_cpu PRIVATE anode_dsp)
    target_compile_options(bench_cpu PRIVATE -O3 -Wall -Wextra)
endif()

# --- Plug-in -------------------------------------------------------------------------------------
if(ANODE_BUILD_PLUGIN)
    include(FetchContent)

    # Uses a local JUCE checkout without downloading when configured with
    #   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.18-security
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(Anode
        COMPANY_NAME                "Ozda"
        BUNDLE_ID                   com.ozda.anode
        PLUGIN_MANUFACTURER_CODE    Ozda
        PLUGIN_CODE                 Ande
        FORMATS                     AU VST3 Standalone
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
    foreach(format IN ITEMS AU VST3 Standalone)
        add_custom_command(TARGET Anode_${format} POST_BUILD
            COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:Anode_${format}>"
            VERBATIM)
    endforeach()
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
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Anode" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1)
    target_link_libraries(plugin_tests PRIVATE anode_dsp juce::juce_audio_utils juce::juce_audio_processors
        juce::juce_recommended_config_flags)
endif()
