# Shared UI of the series: the top bar (theme, Manrope, boxes, arc knobs,
# menus, icons) and the preset browser it opens.
if(NOT TARGET juce::juce_audio_processors OR NOT TARGET juce::juce_gui_basics)
    message(FATAL_ERROR "analog_ui_shared needs the JUCE targets; add JUCE first.")
endif()

set(FONT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../third_party/fonts/manrope")
set(ICON_DIR "${CMAKE_CURRENT_LIST_DIR}/artwork/top-bar")

juce_add_binary_data(analog_topbar_data
    HEADER_NAME TopBarFontData.h
    NAMESPACE TopBarFontData
    SOURCES
        ${FONT_DIR}/Manrope-Regular.ttf
        ${FONT_DIR}/Manrope-Bold.ttf
        ${FONT_DIR}/Manrope-ExtraBold.ttf)
juce_add_binary_data(analog_topbar_icons
    HEADER_NAME TopBarIconData.h
    NAMESPACE TopBarIconData
    SOURCES
        ${ICON_DIR}/power.svg
        ${ICON_DIR}/link.svg)

# Original licence files, copied under distinct names (several are called LICENSE) and embedded.
set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../..")
if(NOT DEFINED ANALOG_CLAP_JUCE_EXTENSIONS_DIR)
    set(ANALOG_CLAP_JUCE_EXTENSIONS_DIR "${ROOT_DIR}/third_party/clap-juce-extensions")
endif()
set(LICENCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/licences")
set(VST3_LICENCE "")
foreach(candidate
        "${JUCE_DIR}/modules/juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt"
        "${JUCE_DIR}/modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt")
    if(NOT VST3_LICENCE AND EXISTS "${candidate}")
        set(VST3_LICENCE "${candidate}")
    endif()
endforeach()
set(LICENCE_SOURCES
    "Licence_Juce.txt|${JUCE_DIR}/LICENSE.md"
    "Licence_Vst3Sdk.txt|${VST3_LICENCE}"
    "Licence_Clap.txt|${ANALOG_CLAP_JUCE_EXTENSIONS_DIR}/clap-libs/clap/LICENSE"
    "Licence_ClapJuceExtensions.txt|${ANALOG_CLAP_JUCE_EXTENSIONS_DIR}/LICENSE.md"
    "Licence_Manrope.txt|${ROOT_DIR}/third_party/fonts/manrope/OFL.txt"
    "Licence_Hiir.txt|${ROOT_DIR}/third_party/hiir/license.txt")
set(LICENCE_COPIES "")
foreach(entry IN LISTS LICENCE_SOURCES)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 copyName)
    list(GET parts 1 original)
    if(NOT original OR NOT EXISTS "${original}")
        message(FATAL_ERROR "Licence file missing for ${copyName}: '${original}'")
    endif()
    configure_file("${original}" "${LICENCE_DIR}/${copyName}" COPYONLY)
    list(APPEND LICENCE_COPIES "${LICENCE_DIR}/${copyName}")
endforeach()
juce_add_binary_data(analog_about_data
    HEADER_NAME AboutData.h
    NAMESPACE AboutData
    SOURCES
        ${CMAKE_CURRENT_LIST_DIR}/artwork/logo/svg/cloudsp-mark-reversed.svg
        ${LICENCE_COPIES})

add_library(analog_ui_shared STATIC
    topbar/TopBarFonts.cpp
    topbar/BoxStrip.cpp
    topbar/TopBarGlyphs.cpp
    topbar/ArcKnob.cpp
    topbar/ControlMotion.cpp
    topbar/IconButton.cpp
    topbar/TopBarMenu.cpp
    topbar/TopBarMenuLayer.cpp
    topbar/OversamplingMenu.cpp
    topbar/TrimLinkController.cpp
    topbar/ExpressionParser.cpp
    topbar/ValueReadout.cpp
    topbar/InputLog.cpp
    topbar/ValueEntry.cpp
    topbar/TopBar.cpp
    about/SystemInfo.cpp
    about/ProductActions.cpp
    about/UpdateCheck.cpp
    about/LicenceText.cpp
    about/AboutOverlay.cpp
    presets/PresetBar.cpp
    presets/PresetMenu.cpp
    presets/PresetDialog.cpp
    presets/PresetOverlay.cpp
    presets/PresetLookAndFeel.cpp)
set_target_properties(analog_ui_shared analog_topbar_data analog_topbar_icons analog_about_data
    PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(analog_ui_shared PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/.."
    "${CMAKE_CURRENT_LIST_DIR}/presets"
    "${CMAKE_CURRENT_LIST_DIR}/../shell"
    "${CMAKE_CURRENT_LIST_DIR}/../../../core")
target_compile_features(analog_ui_shared PUBLIC cxx_std_20)
target_compile_definitions(analog_ui_shared PRIVATE ANALOG_PLUGIN_VERSION="${PROJECT_VERSION}")
target_compile_definitions(analog_ui_shared PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=$<PLATFORM_ID:Linux> JUCE_LOAD_CURL_SYMBOLS_LAZILY=1 JUCE_VST3_CAN_REPLACE_VST2=0)
# The oversampling menu must list the same factors as the DSP (plugins/common/dsp/CMakeLists.txt).
if(DEFINED ANALOG_MAX_OVERSAMPLING)
    target_compile_definitions(analog_ui_shared PUBLIC ANALOG_MAX_OVERSAMPLING=${ANALOG_MAX_OVERSAMPLING})
endif()
target_link_libraries(analog_ui_shared
    PUBLIC
        juce::juce_audio_processors
        juce::juce_gui_basics
    PRIVATE
        analog_topbar_data
        analog_topbar_icons
        analog_about_data
        juce::juce_recommended_config_flags)
