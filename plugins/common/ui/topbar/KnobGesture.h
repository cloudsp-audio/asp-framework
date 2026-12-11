#pragma once

#include "InputLog.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>

namespace analog::topbar {

// The drag rules of every free knob, faceplate and top bar alike. Pure maths:
// the owner feeds it mouse positions and the current modifier keys, and writes
// the value it returns.
// Only one modifier mode is active at a time: the most recently pressed one
// that is still held (like a monophonic synth with last-note priority).
//   Alt:   holds the default value.
//   Ctrl (Cmd on macOS): fine adjust, one tenth of the speed.
//   Shift: snaps to multiples of the knob's snap step, if it has one.
// Whenever the active mode changes, the drag re-anchors on the current value,
// so keys pressed or released mid-drag never make the value jump.
class KnobGesture {
public:
  struct Config {
    double minimum = 0.0;
    double maximum = 1.0;
    double defaultValue = 0.0;
    // Shift rounds to a multiple of this; 0 turns the snap off.
    double shiftSnapStep = 0.0;
  };

  enum class Mode { normal, snap, fine, reset };

  static constexpr double pixelsForFullRange = 250.0;
  static constexpr double fineFactor = 0.1;

  // The modifiers of a mouse-move event can be stale: a host that keeps
  // keyboard focus never sends the key presses to the plugin window, and JUCE
  // refreshes the keys only on mouse down and up. Drag handlers read the keys
  // from the OS.
  static juce::ModifierKeys liveModifiers() {
    return juce::ModifierKeys::getCurrentModifiersRealtime();
  }

  // Alt-click without a drag resets. Windows often drops Alt from the
  // mouse-up event even while the key is held, so the press counts too.
  explicit KnobGesture(Config configuration, const juce::ModifierKeys &pressMods)
      : config(configuration), altAtPress(pressMods.isAltDown()) {}

  bool isResetClick(const juce::ModifierKeys &releaseMods) const {
    return altAtPress || releaseMods.isAltDown();
  }

  // True while Alt holds the default: the value is a reset, not the hand's.
  bool holdsDefault() const { return activeMode() == Mode::reset; }

  // Returns the value to apply at mouse-down (the default if Alt is held,
  // otherwise the current value).
  double begin(double currentValue, float y, const juce::ModifierKeys &mods) {
    held = {};
    heldCount = 0;
    lastY = y;
    raw = output = currentValue;
    update(mods);
    if (activeMode() == Mode::reset)
      raw = output = config.defaultValue;
    ANALOG_UI_INPUT_LOG(juce::String("gesture begin mode=") + name(activeMode()) +
                     " value=" + juce::String(output, 3) + " y=" + juce::String(y));
    return output;
  }

  double drag(float y, const juce::ModifierKeys &mods) {
    update(mods);
    const Mode mode = activeMode();
    if (mode == Mode::reset) {
      raw = output = config.defaultValue;
    } else {
      const double factor = mode == Mode::fine ? fineFactor : 1.0;
      raw = juce::jlimit(config.minimum, config.maximum,
                         raw + (lastY - y) / pixelsForFullRange *
                                   (config.maximum - config.minimum) * factor);
      output = mode == Mode::snap
                   ? juce::jlimit(config.minimum, config.maximum,
                                  std::round(raw / config.shiftSnapStep) *
                                      config.shiftSnapStep)
                   : raw;
    }
    lastY = y;
    ANALOG_UI_INPUT_LOG(juce::String("gesture mode=") + name(mode) +
                     " value=" + juce::String(output, 3) + " y=" + juce::String(y));
    return output;
  }

  // Applies a modifier change that happens without any mouse movement.
  double refresh(const juce::ModifierKeys &mods) { return drag(lastY, mods); }

private:
  static const char *name(Mode mode) {
    switch (mode) {
    case Mode::snap: return "snap";
    case Mode::fine: return "fine";
    case Mode::reset: return "reset";
    default: return "normal";
    }
  }

  Mode activeMode() const {
    return heldCount == 0 ? Mode::normal : held[static_cast<size_t>(heldCount - 1)];
  }

  void update(const juce::ModifierKeys &mods) {
    const bool changed =
        track(Mode::snap, mods.isShiftDown() && config.shiftSnapStep > 0.0) |
        track(Mode::fine, mods.isCommandDown()) | track(Mode::reset, mods.isAltDown());
    if (changed)
      raw = output;
  }

  // Keeps `held` in press order; returns true if the key's state changed.
  bool track(Mode mode, bool down) {
    const auto end = held.begin() + heldCount;
    const auto found = std::find(held.begin(), end, mode);
    if (down == (found != end))
      return false;
    if (down) {
      held[static_cast<size_t>(heldCount++)] = mode;
    } else {
      std::rotate(found, found + 1, end);
      --heldCount;
    }
    return true;
  }

  Config config;
  bool altAtPress;
  double raw = 0.0;
  double output = 0.0;
  float lastY = 0.0f;
  std::array<Mode, 3> held{};
  int heldCount = 0;
};

} // namespace analog::topbar
