cmake_minimum_required(VERSION 3.22)

project(Envelope VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
endif()

option(ENVELOPE_BUILD_TESTS "Build the DSP unit tests" OFF)
option(ENVELOPE_COPY_PLUGIN "Copy the VST3 into the system plug-in folder after building" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional, otherwise JUCE is downloaded)")

# ---------------------------------------------------------------------------
# JUCE
# ---------------------------------------------------------------------------
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# Plug-in
# ---------------------------------------------------------------------------
juce_add_plugin(Envelope
    COMPANY_NAME                "Bebe Audio"
    PRODUCT_NAME                "Envelope Tool"
    BUNDLE_ID                   "com.bebeaudio.envelope"
    PLUGIN_MANUFACTURER_CODE    Bebe
    PLUGIN_CODE                 Envl
    FORMATS                     VST3 Standalone
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${ENVELOPE_COPY_PLUGIN}
    VST3_CATEGORIES             Fx Dynamics)

target_sources(Envelope PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(Envelope PRIVATE Source)

target_compile_definitions(Envelope PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Envelope
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Tests (plain C++, no JUCE)
# ---------------------------------------------------------------------------
if(ENVELOPE_BUILD_TESTS)
    add_executable(EnvelopeDspTests tests/DspTests.cpp)
    enable_testing()
    add_test(NAME EnvelopeDspTests COMMAND EnvelopeDspTests)
endif()
