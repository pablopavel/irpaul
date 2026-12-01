cmake_minimum_required(VERSION 3.22)

project(IRPaul VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is fetched at configure time. IRPaul is GPLv3, which JUCE permits without a paid licence.
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

option(IRPAUL_BUILD_TESTS "Build the IRPaul test runner" ON)

# The DSP engine is plain JUCE code with no plugin wrapper, so tests can drive it directly.
set(IRPAUL_ENGINE_SOURCES
    src/IREngine.cpp
    src/IRFile.cpp
    src/IRTools.cpp
    src/IRLibrary.cpp
    src/ResponseCurve.cpp
    src/IRCapture.cpp)

# Barlow Condensed, the panel lettering from the mock-up (SIL Open Font License, see resources/fonts/OFL.txt).
juce_add_binary_data(IRPaulAssets
    HEADER_NAME IRPaulAssets.h
    NAMESPACE IRPaulAssets
    SOURCES
        resources/fonts/BarlowCondensed-Medium.ttf
        resources/fonts/BarlowCondensed-SemiBold.ttf
        resources/fonts/BarlowCondensed-Bold.ttf)

juce_add_plugin(IRPaul
    COMPANY_NAME "IRPaul"
    BUNDLE_ID "io.github.irpaul"
    PLUGIN_MANUFACTURER_CODE Irpl
    PLUGIN_CODE Irp1
    FORMATS VST3 Standalone
    PRODUCT_NAME "IRPaul"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx)

target_sources(IRPaul PRIVATE
    ${IRPAUL_ENGINE_SOURCES}
    src/LibraryStore.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ResponseScreen.cpp
    src/FaceplateLook.cpp
    src/FaceplateControls.cpp)

target_include_directories(IRPaul PRIVATE src)

target_compile_definitions(IRPaul PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(IRPaul
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        IRPaulAssets
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(IRPAUL_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(IRPaulTests PRODUCT_NAME "IRPaulTests")
    target_sources(IRPaulTests PRIVATE
        ${IRPAUL_ENGINE_SOURCES}
        tests/EngineTests.cpp)
    target_include_directories(IRPaulTests PRIVATE src)
    target_compile_definitions(IRPaulTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(IRPaulTests
        PRIVATE
            juce::juce_audio_formats
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test(NAME engine COMMAND IRPaulTests)

    # Loads the built VST3 like a DAW would, to catch crashes that make a DAW hide the plugin.
    juce_add_console_app(IRPaulLoadCheck PRODUCT_NAME "IRPaulLoadCheck")
    target_sources(IRPaulLoadCheck PRIVATE tests/PluginLoadCheck.cpp)
    target_compile_definitions(IRPaulLoadCheck PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(IRPaulLoadCheck
        PRIVATE
            juce::juce_audio_processors
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_dependencies(IRPaulLoadCheck IRPaul_VST3)

    # Builds the processor and editor directly, loads a test IR and saves a picture of the window.
    juce_add_console_app(IRPaulEditorSnapshot PRODUCT_NAME "IRPaulEditorSnapshot")
    target_sources(IRPaulEditorSnapshot PRIVATE
        ${IRPAUL_ENGINE_SOURCES}
        src/LibraryStore.cpp
        src/PluginProcessor.cpp
        src/PluginEditor.cpp
        src/ResponseScreen.cpp
        src/FaceplateLook.cpp
        src/FaceplateControls.cpp
        tests/EditorSnapshot.cpp)
    target_include_directories(IRPaulEditorSnapshot PRIVATE src)
    target_compile_definitions(IRPaulEditorSnapshot PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="IRPaul"
        JucePlugin_VersionString="${PROJECT_VERSION}"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(IRPaulEditorSnapshot
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            IRPaulAssets
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    # Drives the processor directly: level matching and songs that reopen with their IRs.
    juce_add_console_app(IRPaulProcessorChecks PRODUCT_NAME "IRPaulProcessorChecks")
    target_sources(IRPaulProcessorChecks PRIVATE
        ${IRPAUL_ENGINE_SOURCES}
        src/LibraryStore.cpp
        src/PluginProcessor.cpp
        src/PluginEditor.cpp
        src/ResponseScreen.cpp
        src/FaceplateLook.cpp
        src/FaceplateControls.cpp
        tests/ProcessorChecks.cpp)
    target_include_directories(IRPaulProcessorChecks PRIVATE src)
    target_compile_definitions(IRPaulProcessorChecks PRIVATE
        JucePlugin_Name="IRPaul"
        JucePlugin_VersionString="${PROJECT_VERSION}"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(IRPaulProcessorChecks
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            IRPaulAssets
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test(NAME processor-checks COMMAND IRPaulProcessorChecks)

    add_test(NAME editor-snapshot
             COMMAND IRPaulEditorSnapshot "${CMAKE_BINARY_DIR}/editor-snapshot.png")
    add_test(NAME plugin-load
             COMMAND IRPaulLoadCheck "${CMAKE_BINARY_DIR}/IRPaul_artefacts/$<CONFIG>/VST3/IRPaul.vst3")
endif()
