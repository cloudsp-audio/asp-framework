# Framework tests: real-time helpers, trims, dry/wet mix, latency pad, presets, settings and the
# type-in expression parser. Added by the top-level CMakeLists.txt when ASP_BUILD_TESTS is ON.
asp_find_catch2()

set(ASP_SHELL_DIR "${PROJECT_SOURCE_DIR}/plugins/common/shell")
set(ASP_TOPBAR_DIR "${PROJECT_SOURCE_DIR}/plugins/common/ui/topbar")

# The allocation counter replaces global operator new, so its objects go into each test program.
add_library(asp_test_harness OBJECT common/DeviceHarness.cpp common/AllocationCounter.cpp)
target_include_directories(asp_test_harness PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(asp_test_harness PUBLIC analog::core analog::shared_dsp Catch2::Catch2)

add_library(asp_test_juce INTERFACE)
target_include_directories(asp_test_juce INTERFACE "${ASP_SHELL_DIR}/presets" "${ASP_SHELL_DIR}/settings")
target_compile_definitions(asp_test_juce INTERFACE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=$<PLATFORM_ID:Linux> JUCE_LOAD_CURL_SYMBOLS_LAZILY=1 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(asp_test_juce INTERFACE juce::juce_audio_processors juce::juce_recommended_config_flags)

function(asp_add_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBS" ${ARGN})
    add_executable(${name} ${ARG_SOURCES})
    target_link_libraries(${name} PRIVATE asp_test_harness Catch2::Catch2WithMain ${ARG_LIBS})
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME ${name} COMMAND ${name})
endfunction()

asp_add_test(rt_denormal_guard_test SOURCES components/rt_denormal_guard_test.cpp)
asp_add_test(source_branch_test SOURCES components/s1_source_branch_test.cpp)
asp_add_test(gain_trim_test SOURCES components/extras/gain_trim_test.cpp)
asp_add_test(dry_wet_mix_test SOURCES components/extras/dry_wet_mix_test.cpp common/TestDevices.cpp)
asp_add_test(latency_pad_test SOURCES components/extras/oversampling/latency_pad_test.cpp)
asp_add_test(user_settings_test
    SOURCES plugin/settings/user_settings_test.cpp "${ASP_SHELL_DIR}/settings/UserSettings.cpp"
    LIBS asp_test_juce)
asp_add_test(preset_manager_test
    SOURCES plugin/presets/preset_manager_test.cpp "${ASP_SHELL_DIR}/presets/PresetManager.cpp"
            "${ASP_SHELL_DIR}/settings/UserSettings.cpp"
    LIBS asp_test_juce)
asp_add_test(expression_parser_test
    SOURCES ui/topbar/expression_parser_test.cpp "${ASP_TOPBAR_DIR}/ExpressionParser.cpp"
    LIBS asp_test_juce)
target_include_directories(expression_parser_test PRIVATE "${ASP_TOPBAR_DIR}")
