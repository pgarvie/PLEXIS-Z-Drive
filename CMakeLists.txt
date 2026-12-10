cmake_minimum_required(VERSION 3.22)

project(PlexisZDrive VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# JUCE : copie locale dans third_party/JUCE si présente, sinon téléchargement
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    add_subdirectory(third_party/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(PlexisZDrive
    COMPANY_NAME "PLEXIS Labs"
    PLUGIN_MANUFACTURER_CODE Plxs
    PLUGIN_CODE Zdrv
    FORMATS VST3 Standalone
    PRODUCT_NAME "PLEXIS Z-Drive"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion)

target_sources(PlexisZDrive PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(PlexisZDrive PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(PlexisZDrive
    PRIVATE
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Tests unitaires du noyau DSP (sans JUCE)
option(ZDRIVE_BUILD_TESTS "Build DSP unit tests" OFF)
if(ZDRIVE_BUILD_TESTS)
    add_executable(ZDriveDspTests Tests/DspTests.cpp)
    if(MSVC)
        target_compile_options(ZDriveDspTests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(ZDriveDspTests PRIVATE -Wall -Wextra)
    endif()
endif()

# Rendu headless de l'éditeur en PNG + contrôle processeur/état (optionnel, nécessite JUCE)
option(ZDRIVE_BUILD_SNAPSHOT "Build headless editor snapshot tool" OFF)
if(ZDRIVE_BUILD_SNAPSHOT)
    juce_add_console_app(ZDriveSnapshot PRODUCT_NAME "ZDriveSnapshot")
    target_sources(ZDriveSnapshot PRIVATE
        Tests/Snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(ZDriveSnapshot PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(ZDriveSnapshot PRIVATE
        juce::juce_audio_utils juce::juce_gui_extra juce::juce_recommended_config_flags)
endif()
