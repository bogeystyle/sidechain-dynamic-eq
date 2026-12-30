cmake_minimum_required(VERSION 3.22)

# macOS settings have to be set before project(); afterwards they are ignored.
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "")

# VERSION is the single source of the plugin version.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" SDEQ_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(SidechainEQ VERSION ${SDEQ_VERSION})

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(cmake/CPM.cmake)

# JUCE tags have no "v" prefix, so the gh: shorthand cannot be used.
CPMAddPackage(NAME JUCE GITHUB_REPOSITORY juce-framework/JUCE GIT_TAG 9.0.5 GIT_SHALLOW TRUE)

# Top level, so `ctest --test-dir build` sees tests registered in subdirectories.
include(CTest)

# OFF starts the plugin with the sidechain bus disabled (for testing hosts).
option(SDEQ_SIDECHAIN_DEFAULT_ON "Sidechain bus enabled by default" ON)

juce_add_plugin(SidechainEQ
    COMPANY_NAME "Charlie"
    PLUGIN_MANUFACTURER_CODE Chrl
    PLUGIN_CODE Sdeq
    FORMATS AU
    AU_MAIN_TYPE kAudioUnitType_Effect
    PLUGIN_NAME "Sidechain Dynamic EQ"
    PRODUCT_NAME "SidechainDynamicEQ"
    BUNDLE_ID com.chrl.sidechaindynamiceq
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

# The plugin's own sources, also built by the processor tests (tests/CMakeLists.txt).
set(SDEQ_PLUGIN_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/PluginProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/ParameterLayout.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/PluginState.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/KeyProbe.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/editor/BandCard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/editor/BandMeter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/editor/BandPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/editor/CurveView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/editor/PluginEditor.cpp)

target_sources(SidechainEQ PRIVATE ${SDEQ_PLUGIN_SOURCES})
target_include_directories(SidechainEQ PRIVATE src)
target_compile_definitions(SidechainEQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    SDEQ_SIDECHAIN_DEFAULT_ON=$<BOOL:${SDEQ_SIDECHAIN_DEFAULT_ON}>)
target_link_libraries(SidechainEQ
    PRIVATE juce::juce_audio_utils
            sdeq_dsp
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

# Lets scripts find the built bundle without guessing JUCE's artefacts path.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/au-bundle-path.txt"
     CONTENT "$<TARGET_BUNDLE_DIR:SidechainEQ_AU>")

# Framework-free DSP library (standard headers only): no JUCE link, no JUCE flags, and
# no floating-point optimization flags that could delete the isfinite checks.
add_library(sdeq_dsp STATIC src/dsp/Svf.cpp src/dsp/Band.cpp src/dsp/DynamicEqEngine.cpp)
target_include_directories(sdeq_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(sdeq_dsp PUBLIC cxx_std_20)
target_compile_options(sdeq_dsp PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)

add_subdirectory(tests)
