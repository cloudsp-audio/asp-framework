# Third-party code for the ASP builds, pinned in one place. Nothing here is patched.
#   JUCE                  JUCE_DIR (environment or -DJUCE_DIR=...) if set, otherwise downloaded.
#   clap-juce-extensions  downloaded at a fixed commit (with its CLAP submodules).
#   Catch2                downloaded at a fixed tag, only when the tests are built.
include(FetchContent)

set(ASP_JUCE_TAG "9.0.5")
set(ASP_CLAP_JUCE_EXTENSIONS_COMMIT "3837f4a6ed2ab0ba46aba69ae5b7041c7c64ce74")
set(ASP_CATCH2_TAG "v3.8.1")

# Sets JUCE_DIR to a JUCE source folder; the plugin and UI build files add it themselves.
macro(asp_find_juce)
    set(JUCE_DIR "$ENV{JUCE_DIR}" CACHE PATH "Path to a JUCE checkout (empty: download JUCE)")
    if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
        message(STATUS "JUCE_DIR not set: downloading JUCE ${ASP_JUCE_TAG}")
        # SOURCE_SUBDIR points at a folder without CMakeLists.txt, so JUCE is only downloaded here.
        FetchContent_Declare(juce
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG ${ASP_JUCE_TAG}
            GIT_SHALLOW TRUE
            SOURCE_SUBDIR download-only)
        FetchContent_MakeAvailable(juce)
        set(JUCE_DIR "${juce_SOURCE_DIR}")
    endif()
endmacro()

# Sets ANALOG_CLAP_JUCE_EXTENSIONS_DIR; the plugin build file adds it after JUCE.
macro(asp_find_clap_juce_extensions)
    FetchContent_Declare(clap_juce_extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG ${ASP_CLAP_JUCE_EXTENSIONS_COMMIT}
        SOURCE_SUBDIR download-only)
    FetchContent_MakeAvailable(clap_juce_extensions)
    set(ANALOG_CLAP_JUCE_EXTENSIONS_DIR "${clap_juce_extensions_SOURCE_DIR}")
endmacro()

macro(asp_find_catch2)
    if(NOT TARGET Catch2::Catch2WithMain)
        FetchContent_Declare(Catch2
            GIT_REPOSITORY https://github.com/catchorg/Catch2.git
            GIT_TAG ${ASP_CATCH2_TAG}
            GIT_SHALLOW TRUE
            SYSTEM)
        FetchContent_MakeAvailable(Catch2)
    endif()
endmacro()
