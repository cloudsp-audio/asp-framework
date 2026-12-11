#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace analog::topbar {

// Every colour the bar, extras, readout, type-in box, menus, preset browser and
// dialogs draw. One instance per plugin; a plugin that needs another look
// overrides fields on its copy. Names follow the project's colour notes.
// Section 1 holds the base values. Section 2 gives every role its own token,
// defined as a reference to a base so roles match by default and can be split
// later by giving a role its own value. Hardware colours live in the SVGs.
struct Theme {
  // 1. Base values
  juce::Colour background{0xff1a1a1a};
  juce::Colour boxOutline{0xff585858};
  // near-duplicate of background, see colors.md
  juce::Colour boxFill{0xff1f1f1f};
  juce::Colour active{0xff3a66e2};
  // near-duplicate of background, see colors.md
  juce::Colour textOnActive{0xff181818};
  juce::Colour text{0xffaeaeae};
  juce::Colour separator{0xff323232};
  juce::Colour hardwareDim{0x59000000};
  juce::Colour readoutBackground{0xe0101010};
  juce::Colour dialogScrim{0x99000000};
  juce::Colour transparent{0x00000000};
  // Must equal the fill in plugins/common/ui/artwork/top-bar/link.svg and power.svg:
  // IconButton recolours the icon from this value.
  juce::Colour iconSvgFill{0xff3a66e2};
  juce::Colour arcZeroTick = juce::Colours::white.withAlpha(0.7f);

  // 2. Roles
  // Bar (a device may override barBackground with a tinted copy)
  juce::Colour barBackground = background;
  juce::Colour barSeparator = separator;
  // Box strips (preset arrows and name, processing mode, menu button)
  juce::Colour boxCellFill = boxFill;
  juce::Colour boxCellFillActive = active;
  juce::Colour boxCellOutline = boxOutline;
  juce::Colour boxCellText = text;
  juce::Colour boxCellTextActive = textOnActive;
  // Arc knobs
  juce::Colour arcTrack = boxOutline;
  juce::Colour arcTrackFull = active;
  juce::Colour arcValue = text;
  juce::Colour arcValueActive = active;
  juce::Colour arcZeroTickLinked = active;
  juce::Colour knobLabel = text;
  juce::Colour knobLabelFull = active;
  juce::Colour knobLabelLinked = active;
  juce::Colour knobLabelAtZero = boxOutline;
  // Icon buttons
  juce::Colour iconOn = active;
  juce::Colour iconOff = boxOutline;
  // Top bar menus
  juce::Colour menuBackground = boxFill;
  juce::Colour menuBorder = boxOutline;
  juce::Colour menuRule = boxOutline;
  juce::Colour menuTitleText = text;
  juce::Colour menuText = text;
  juce::Colour menuTextSelected = active;
  juce::Colour menuFooterText = text;
  juce::Colour menuDim = hardwareDim;
  // Value readout and type-in box
  juce::Colour readoutFill = readoutBackground;
  juce::Colour readoutText = text;
  juce::Colour entryFill = readoutBackground;
  juce::Colour entryText = text;
  juce::Colour entryUnitText = text;
  juce::Colour entryCaret = text;
  juce::Colour entrySelection = active;
  juce::Colour entrySelectedText = textOnActive;
  juce::Colour entryFieldBackground = transparent;
  juce::Colour entryFieldOutline = transparent;
  // Preset browser and dialogs
  juce::Colour cardFill = boxFill;
  juce::Colour cardEdge = boxOutline;
  juce::Colour rowText = text;
  juce::Colour rowTextDisabled = boxOutline;
  juce::Colour rowSeparator = cardEdge;
  juce::Colour scrollThumb = cardEdge;
  juce::Colour notesText = text;
  juce::Colour fieldBackground = background;
  juce::Colour fieldText = text;
  juce::Colour fieldCaret = text;
  juce::Colour fieldOutline = cardEdge;
  juce::Colour fieldOutlineFocused = active;
  juce::Colour fieldSelection = active;
  juce::Colour fieldPlaceholder = boxOutline;
  juce::Colour buttonText = text;
  juce::Colour buttonAccept = active;
  juce::Colour dialogTitle = text;
  juce::Colour dialogText = text;
  juce::Colour dialogLabel = boxOutline;
  juce::Colour presetDim = hardwareDim;

  static constexpr float hoverBrightnessFactor = 1.35f;
  static constexpr float backplateMix = 0.05f;

  juce::Colour hovered(juce::Colour colour) const {
    return colour.withMultipliedBrightness(hoverBrightnessFactor);
  }
  juce::Colour pick(juce::Colour colour, bool hover) const {
    return hover ? hovered(colour) : colour;
  }

  // Computed hover colours, always derived from the current tokens.
  juce::Colour menuRowHover() const { return hovered(menuBackground); }
  juce::Colour buttonFill() const { return hovered(cardFill); }
  juce::Colour rowHoverFill() const { return hovered(cardFill); }
  juce::Colour rowHoverText() const { return hovered(rowText); }

  // The bar background is the series grey with 5 % of the hardware's plate
  // colour mixed in, so each plugin's bar leans toward its own panel.
  static Theme forBackplate(juce::Colour backplate) {
    Theme theme;
    theme.barBackground = theme.background.interpolatedWith(backplate, backplateMix);
    return theme;
  }

  static const Theme &series() {
    static const Theme theme;
    return theme;
  }
};

// Sizes in logical px at 100 % UI scale. The mockup is 4x of these; the
// Affinity "pt" values of the spec convert at pxPerPoint, derived from the
// mockup: Manrope cap height 10.5 px / 0.72 em / 3.5 pt, and the knob stroke
// 2.5 px / 0.6 pt, both give 4.17 px per pt.
namespace metrics {
inline constexpr float pxPerPoint = 25.0f / 6.0f;
inline constexpr float fontSize = 3.5f * pxPerPoint;
inline constexpr float borderWidth = 0.2f * pxPerPoint;
inline constexpr float knobStroke = 0.6f * pxPerPoint;
inline constexpr float separatorWidth = 0.5f * pxPerPoint;
inline constexpr float chevronStroke = borderWidth;
inline constexpr float hamburgerStroke = 0.9f;
inline constexpr float underlineStroke = 1.0f;

inline constexpr int barHeight = 40;
inline constexpr float barCentreY = 20.0f;
inline constexpr float boxHeight = 26.0f;
inline constexpr float boxTop = barCentreY - boxHeight / 2.0f;

inline constexpr float knobDiameter = 22.0f;
inline constexpr float knobOuterRadius = (knobDiameter + knobStroke) / 2.0f;
inline constexpr float knobSweepDegrees = 300.0f;
inline constexpr float knobCentreY = 19.5f;
inline constexpr float knobLabelGap = 4.5f;
inline constexpr float iconPowerSize = 20.0f;
inline constexpr float iconLinkSize = 18.0f;

inline constexpr float boxTextBaseline = 25.25f;
inline constexpr float labelBaseline = 26.0f;
inline constexpr float presetNameBaseline = 26.0f;
} // namespace metrics

} // namespace analog::topbar
