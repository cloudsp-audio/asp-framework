#pragma once

namespace analog::settings {

// Root state tree property ("1"/"0"). Global option like the UI scale: set from the settings
// file, not a host parameter, never saved in the plugin state, presets or A/B.
inline constexpr const char *gpuAccelerationKey = "x_gpu_acceleration";
inline constexpr bool defaultGpuAcceleration = true;

} // namespace analog::settings
