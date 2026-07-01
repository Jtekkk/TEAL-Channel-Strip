# ==============================================================================
# TEAL Channel Strip — DSP unit-test suite
#
# The DSP core is deliberately JUCE-independent, so this test suite builds with a
# plain C++17 compiler (no JUCE, no plugin host). Each test_*.cpp is a standalone
# executable registered with CTest. Run with:  ctest --output-on-failure
# ==============================================================================

cmake_minimum_required(VERSION 3.20)

# Allow building the tests on their own (e.g. in CI or a headless container)
# without configuring the whole plugin/JUCE tree.
if (NOT DEFINED PROJECT_NAME)
    project(TealChannelStripTests CXX)
    enable_testing()
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

set(TEAL_TEST_SOURCES
    test_core.cpp
    test_oversampler_sat.cpp
    test_support.cpp
    test_filter.cpp
    test_gate.cpp
    test_compressor.cpp
    test_limiter.cpp
    test_eq.cpp
    test_exciter.cpp
    test_character.cpp
    test_stereo.cpp
    test_delay.cpp
)

foreach(test_src ${TEAL_TEST_SOURCES})
    get_filename_component(test_name ${test_src} NAME_WE)
    # Only add tests whose source actually exists yet (modules land incrementally).
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${test_src}")
        add_executable(${test_name} ${test_src})
        target_compile_features(${test_name} PRIVATE cxx_std_17)
        if (MSVC)
            target_compile_options(${test_name} PRIVATE /W4 /fp:strict)
        else()
            target_compile_options(${test_name} PRIVATE -Wall -Wextra)
        endif()
        add_test(NAME ${test_name} COMMAND ${test_name})
    endif()
endforeach()
