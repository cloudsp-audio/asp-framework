cmake_minimum_required(VERSION 3.25)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" ASP_VERSION LIMIT_COUNT 1)
string(STRIP "${ASP_VERSION}" ASP_VERSION)
project(asp_framework VERSION ${ASP_VERSION} LANGUAGES C CXX)

option(ASP_BUILD_UI "Build the shared JUCE user interface library" ON)
option(ASP_BUILD_TESTS "Build the framework tests (downloads Catch2)" ON)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/AspDependencies.cmake")

# Sound-model parts (no JUCE) and the shared DSP extras: trims, mix, latency pad, oversampling.
add_subdirectory(core)
add_subdirectory(plugins/common/dsp)

if(ASP_BUILD_UI OR ASP_BUILD_TESTS)
    asp_find_juce()
    add_subdirectory("${JUCE_DIR}" juce EXCLUDE_FROM_ALL)
endif()
if(ASP_BUILD_UI)
    asp_find_clap_juce_extensions()
    add_subdirectory(plugins/common/ui)
endif()
if(ASP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
