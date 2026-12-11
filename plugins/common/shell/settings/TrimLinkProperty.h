#pragma once

// Property on the processor's APVTS state tree: true when Output mirrors Input
// (output = -input). State only, not a parameter; kept in the session, presets and A/B slots.
inline constexpr const char *trimLinkKey = "x_trim_link";
inline constexpr bool defaultTrimLink = false;
