cmake_minimum_required(VERSION 3.21)

# The shared DSP extras of every plugin: trims, dry/wet mix, latency pad and oversampling.
# Plain C++20, no JUCE. Configure it on its own (cmake -S plugins/common/dsp) or add it after core/.
project(analog_shared_dsp LANGUAGES CXX)

if(NOT TARGET analog::core)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../../core" core)
endif()

add_library(analog_shared_dsp STATIC
    DryWetMix.cpp
    GainTrim.cpp
    LatencyPad.cpp
    oversampling/FirHalfband.cpp
    oversampling/OversampledDevice.cpp
    oversampling/Oversampler.cpp
    oversampling/OversamplingController.cpp
    oversampling/OversamplingDesign.cpp
)
add_library(analog::shared_dsp ALIAS analog_shared_dsp)

# Includes are written from the plugins/common/ folder: "dsp/oversampling/Oversampler.h".
target_include_directories(analog_shared_dsp PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/..>
)

# HIIR halfband filters (plan shared/online-offline-oversampling T01). SYSTEM keeps its headers out of
# the strict warning flags; on MSVC CMake maps it to /external:I with /external:W0.
target_include_directories(analog_shared_dsp SYSTEM PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../../../third_party/hiir>
)

# The highest oversampling factor a build offers (menu, stored values and prepared instances).
# The default is the last choice.
set(ANALOG_OVERSAMPLING_CHOICES 4)
list(GET ANALOG_OVERSAMPLING_CHOICES -1 ANALOG_DEFAULT_MAX_OVERSAMPLING)
list(JOIN ANALOG_OVERSAMPLING_CHOICES ", " ANALOG_CHOICES_TEXT)
set(ANALOG_MAX_OVERSAMPLING ${ANALOG_DEFAULT_MAX_OVERSAMPLING} CACHE STRING
    "Highest oversampling factor: ${ANALOG_CHOICES_TEXT}")
set_property(CACHE ANALOG_MAX_OVERSAMPLING PROPERTY STRINGS ${ANALOG_OVERSAMPLING_CHOICES})
if(NOT ANALOG_MAX_OVERSAMPLING IN_LIST ANALOG_OVERSAMPLING_CHOICES)
    message(FATAL_ERROR
        "ANALOG_MAX_OVERSAMPLING must be one of ${ANALOG_CHOICES_TEXT}, not '${ANALOG_MAX_OVERSAMPLING}'.")
endif()
target_compile_definitions(analog_shared_dsp PUBLIC ANALOG_MAX_OVERSAMPLING=${ANALOG_MAX_OVERSAMPLING})

option(ANALOG_HALFBAND_SCALAR "Use HIIR's scalar (FPU) halfbands instead of SSE/NEON" OFF)
if(ANALOG_HALFBAND_SCALAR)
    target_compile_definitions(analog_shared_dsp PUBLIC ANALOG_HALFBAND_SCALAR=1)
endif()

# PUBLIC: the extras use core's DeviceProcessor and denormal guard, and inherit its sanitizer flags.
target_link_libraries(analog_shared_dsp PUBLIC analog::core)

target_compile_features(analog_shared_dsp PUBLIC cxx_std_20)
# Plugins are shared libraries: Linux needs position-independent code in every static library they link.
set_target_properties(analog_shared_dsp PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)

# Never add -ffast-math or /fp:fast here: it breaks NaN checks and bit-exact determinism.
if(MSVC)
    target_compile_options(analog_shared_dsp PRIVATE /W4 /WX /permissive- /utf-8)
else()
    target_compile_options(analog_shared_dsp PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
