#pragma once

#include "TopBarTheme.h"

namespace analog::topbar::layout {

// Logical px at 100 % scale. Box edges are border centre lines; knob edges are
// the outer edge of the arc stroke; icon edges are the icon's bounds.

// Between separate elements: preset frame to A/B frame, A/B frame to the Input
// knob, bypass icon to the mode box, mode box to the hamburger box.
inline constexpr float elementGap = 8.0f;
// Link icon to the In label, to the Out knob, and Out label to the Mix knob. Even, so the icon stays crisp.
inline constexpr float linkGap = 8.0f;
inline constexpr float modeTextPadding = 10.0f;
inline constexpr float rightEdgeInset = 9.62f;

inline constexpr float presetPrevLeft = 9.62f;
inline constexpr float presetNextLeft = 36.39f;
inline constexpr float presetNameLeft = 62.39f;
inline constexpr float presetNameRight = 302.38f;

inline constexpr float abBoxWidth = metrics::boxHeight;
inline constexpr float abLeft = presetNameRight + elementGap;
inline constexpr float abMiddle = abLeft + abBoxWidth;
inline constexpr float abRight = abMiddle + abBoxWidth;

inline constexpr float inputKnobX = abRight + elementGap + metrics::knobOuterRadius;
inline constexpr float linkIconY = 20.5f;

inline constexpr float hamburgerWidth = metrics::boxHeight;

} // namespace analog::topbar::layout
