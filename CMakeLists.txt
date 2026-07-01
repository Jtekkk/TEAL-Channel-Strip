# ==============================================================================
# TEAL Channel Strip — Console-Style Channel Processor
# TEKK Engineering Audio Labs
#
# Builds a VST3 / AU / Standalone plugin with JUCE, plus a JUCE-free DSP test
# suite. JUCE is fetched automatically (pin below) unless you point JUCE_DIR at a
# local copy.
#
# Common configurations
#   Full plugin + tests:
#     cmake -B build -DCMAKE_BUILD_TYPE=Release
#     cmake --build build
#   Tests only (no JUCE / network needed):
#     cmake -B build-tests -DTEAL_BUILD_PLUGIN=OFF
#     cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
# ==============================================================================

cmake_minimum_required(VERSION 3.20)

project(TealChannelStrip
    VERSION 1.0.0
    DESCRIPTION "TEAL Channel Strip — console-style channel processor"
    LANGUAGES C CXX)   # JUCE needs C enabled (juceaide, module C sources)

# ------------------------------------------------------------------ options ---
option(TEAL_BUILD_PLUGIN "Build the JUCE plugin (VST3/AU/Standalone)" ON)
option(TEAL_BUILD_TESTS  "Build the JUCE-free DSP unit-test suite"     ON)
option(TEAL_BUILD_AU     "Build the AU format (macOS only)"            ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ------------------------------------------------------------------- tests ----
# The DSP core has no JUCE dependency, so the test tree can always be built.
if (TEAL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(Tests)
endif()

# ------------------------------------------------------------------ plugin -----
if (TEAL_BUILD_PLUGIN)
    include(FetchContent)

    # Pin a specific JUCE tag for reproducible builds. Override with -DJUCE_DIR
    # to use a local checkout (offline builds).
    set(TEAL_JUCE_TAG "8.0.4" CACHE STRING "JUCE git tag to fetch")

    if (DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
        message(STATUS "TEAL: using local JUCE at ${JUCE_DIR}")
        add_subdirectory(${JUCE_DIR} juce EXCLUDE_FROM_ALL)
    else()
        message(STATUS "TEAL: fetching JUCE ${TEAL_JUCE_TAG}")
        FetchContent_Declare(juce
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG        ${TEAL_JUCE_TAG}
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(juce)
    endif()

    set(TEAL_FORMATS VST3 Standalone)
    if (APPLE AND TEAL_BUILD_AU)
        list(APPEND TEAL_FORMATS AU)
    endif()

    juce_add_plugin(TealChannelStrip
        PLUGIN_MANUFACTURER_CODE  Tekk
        PLUGIN_CODE               Tcst
        COMPANY_NAME              "TEKK Engineering Audio Labs"
        PRODUCT_NAME              "TEAL Channel Strip"
        BUNDLE_ID                 com.tekkaudiolabs.tealchannelstrip
        IS_SYNTH                  FALSE
        NEEDS_MIDI_INPUT          FALSE
        NEEDS_MIDI_OUTPUT         FALSE
        IS_MIDI_EFFECT            FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD   FALSE
        VST3_CATEGORIES           "Fx" "Dynamics" "EQ"
        AU_MAIN_TYPE              "kAudioUnitType_Effect"
        FORMATS                   ${TEAL_FORMATS})

    juce_generate_juce_header(TealChannelStrip)

    file(GLOB_RECURSE TEAL_PLUGIN_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Source/plugin/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/*.cpp")

    target_sources(TealChannelStrip PRIVATE ${TEAL_PLUGIN_SOURCES})

    target_include_directories(TealChannelStrip PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Source")

    target_compile_definitions(TealChannelStrip PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0)

    target_link_libraries(TealChannelStrip PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
        PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
endif()
