cmake_minimum_required(VERSION 3.21)

project(analog_core LANGUAGES CXX)

option(ANALOG_CORE_SANITIZE "Build analog_core and its consumers with sanitizers" OFF)

# Every device model in devices/<id>/ is part of the library. A published device repository adds
# its own devices/<id>/ sources to analog_core from its top-level CMakeLists.txt instead.
file(GLOB ANALOG_DEVICE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/devices/*/*.cpp")
add_library(analog_core STATIC
    components/realtime/ScopedDenormalFlush.cpp
    components/transformer/TransformerSourceBranch.cpp
    ${ANALOG_DEVICE_SOURCES}
)
add_library(analog::core ALIAS analog_core)

target_include_directories(analog_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

target_compile_features(analog_core PUBLIC cxx_std_20)
# Plugins are shared libraries: Linux needs position-independent code in every static library they link.
set_target_properties(analog_core PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)

# Never add -ffast-math or /fp:fast here: it breaks NaN checks and bit-exact determinism.
if(MSVC)
    target_compile_options(analog_core PRIVATE /W4 /WX /permissive- /utf-8)
else()
    target_compile_options(analog_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(ANALOG_CORE_SANITIZE)
    if(MSVC)
        # /Zi: MSVC warns (C5072, an error under /WX) when ASan has no debug info.
        target_compile_options(analog_core PUBLIC /fsanitize=address /Zi)
        target_link_options(analog_core INTERFACE /INCREMENTAL:NO)
    else()
        target_compile_options(analog_core PUBLIC
            -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(analog_core PUBLIC -fsanitize=address,undefined)
    endif()
endif()
