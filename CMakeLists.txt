cmake_minimum_required(VERSION 3.22)
# Must come before project(), otherwise CMake ignores them.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")   # current Xcode no longer accepts 10.15
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")   # Universal: Apple Silicon + Intel
project(StemSplit VERSION 2.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} juce)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# macOS only: AU + VST3 (+ Standalone app for quick testing)
set(STEMSPLIT_FORMATS AU VST3 Standalone)

juce_add_plugin(StemSplit
    COMPANY_NAME "Jacob"
    BUNDLE_ID "com.jacob.stemsplit"
    PLUGIN_MANUFACTURER_CODE Jcob
    PLUGIN_CODE StSp
    FORMATS ${STEMSPLIT_FORMATS}
    PRODUCT_NAME "StemSplit"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(StemSplit PRIVATE
    Source/Stems.h
    Source/Style.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SeparatorJob.cpp
    Source/StemView.cpp
    Source/MidiConverter.cpp
    Source/Backend.cpp)

target_compile_definitions(StemSplit PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(StemSplit
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

# Optional: headless editor screenshot (cmake -DSTEMSPLIT_SNAPSHOT=ON)
option(STEMSPLIT_SNAPSHOT "Build the StemSplitSnapshot tool" OFF)
if(STEMSPLIT_SNAPSHOT)
    juce_add_console_app(StemSplitSnapshot PRODUCT_NAME "StemSplitSnapshot")
    target_sources(StemSplitSnapshot PRIVATE tools/Snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp
        Source/SeparatorJob.cpp Source/StemView.cpp Source/MidiConverter.cpp Source/Backend.cpp)
    target_compile_definitions(StemSplitSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="StemSplit" JucePlugin_Manufacturer="Jacob")
    target_link_libraries(StemSplitSnapshot PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
endif()
