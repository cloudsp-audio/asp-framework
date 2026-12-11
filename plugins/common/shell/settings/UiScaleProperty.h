#pragma once

// Property on the processor's APVTS state tree holding the UI scale in percent.
// Global option: set from the settings file, never saved in the plugin state, presets or A/B.
inline constexpr const char *uiScalePercentKey = "x_ui_scale_percent";
inline constexpr int defaultUiScalePercent = 100;
