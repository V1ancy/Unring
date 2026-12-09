cmake_minimum_required(VERSION 3.22)
project(Unring VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(UNRING_JUCE_TAG "8.0.4" CACHE STRING "JUCE version")
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ${UNRING_JUCE_TAG}
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(FORMATS VST3)
if(APPLE)
    list(APPEND FORMATS AU)
endif()

juce_add_plugin(Unring
    COMPANY_NAME "Dietcoke audio"
    BUNDLE_ID "com.dietcokeaudio.unring"
    PRODUCT_NAME "Unring"
    PLUGIN_MANUFACTURER_CODE Dcka
    PLUGIN_CODE Unrg
    FORMATS ${FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx|Dynamics|EQ")

juce_add_binary_data(UnringFonts SOURCES
    Resources/fonts/Inter-Light.otf
    Resources/fonts/Inter-Regular.otf
    Resources/fonts/Inter-Medium.otf
    Resources/fonts/Inter-SemiBold.otf)

target_sources(Unring PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Unring PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(MSVC)
    target_compile_options(Unring PRIVATE /utf-8)
endif()

target_link_libraries(Unring
    PRIVATE UnringFonts juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(UNRING_TESTS "Build offline test tools" OFF)
if(UNRING_TESTS)
    juce_add_console_app(UnringSnapshot PRODUCT_NAME "UnringSnapshot")
    target_sources(UnringSnapshot PRIVATE tests/snapshot.cpp)
    target_compile_definitions(UnringSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(UnringSnapshot PRIVATE Unring UnringFonts juce::juce_audio_utils)
endif()
