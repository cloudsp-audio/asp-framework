#pragma once

namespace analog::settings {

// Root state tree property ("1"/"0"), handled like GPU Acceleration: set from the settings
// file, not a host parameter, never saved in the plugin state, presets or A/B.
inline constexpr const char *animationsKey = "x_animations";
inline constexpr bool defaultAnimations = true;

} // namespace analog::settings
