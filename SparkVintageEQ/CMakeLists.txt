cmake_minimum_required(VERSION 3.22)
project(SparkVintageEQ VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

set(EQ_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND EQ_FORMATS AU)
endif()

# One plugin per model, all built from the same sources.
function(add_vintage_eq target product code model)
    juce_add_plugin(${target}
        COMPANY_NAME                "Spark Audio"
        BUNDLE_ID                   com.sparkaudio.${target}
        PLUGIN_MANUFACTURER_CODE    Sprk
        PLUGIN_CODE                 ${code}
        FORMATS                     ${EQ_FORMATS}
        PRODUCT_NAME                "${product}"
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            FALSE
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     FALSE
        VST3_CATEGORIES             Fx EQ
        AU_MAIN_TYPE                kAudioUnitType_Effect)

    target_sources(${target} PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Models.cpp)

    target_compile_definitions(${target} PUBLIC
        SPARK_EQ_MODEL=${model}
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endfunction()

add_vintage_eq(SparkPunchEQ "Spark Punch EQ" Spe1 0)
add_vintage_eq(SparkBritEQ  "Spark Brit EQ"  Spe2 1)
add_vintage_eq(SparkTubeEQ  "Spark Tube EQ"  Spe3 2)
