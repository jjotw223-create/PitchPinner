cmake_minimum_required(VERSION 3.22)
project(PitchPin VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET 10.13 CACHE STRING "")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                     GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(PitchPin
    PRODUCT_NAME "PitchPin"
    COMPANY_NAME "PitchPin"
    PLUGIN_MANUFACTURER_CODE Ptpn
    PLUGIN_CODE Ppin
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx "Pitch Shift"
    NEEDS_MIDI_INPUT TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE)

target_sources(PitchPin PRIVATE src/Plugin.cpp)
target_compile_definitions(PitchPin PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(PitchPin PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
