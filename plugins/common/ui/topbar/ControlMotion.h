#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace analog::topbar {

class ControlMotion;

// One vblank attachment shared by every moving control in the process. It
// exists only while at least one control moves, so an idle editor costs
// nothing. Message thread only.
class ControlMotionClock : private juce::AsyncUpdater {
public:
  ControlMotionClock() { moving.reserve(32); }
  ~ControlMotionClock() override { cancelPendingUpdate(); }

  void add(ControlMotion &motion);
  void remove(ControlMotion &motion);
  // Ends at once every motion of a control inside root (root included).
  void finishInside(const juce::Component &root);

private:
  void tick();
  // Picks a host that still moves, or detaches. Never called from inside the
  // vblank callback, because it may destroy the attachment that is calling.
  void refreshHost();
  void attachTo(juce::Component *newHost);
  void handleAsyncUpdate() override { refreshHost(); }

  std::vector<ControlMotion *> moving;
  juce::VBlankAttachment vblank;
  juce::Component *host = nullptr;
};

// The drawn position of one control easing toward its value with a
// time-based ease-out. Visual only: the parameter always changes at once.
class ControlMotion {
public:
  // Switches motion off or on for every control inside root (the editor).
  // Off ends running motions at once; every later change is drawn instantly,
  // so no vblank attachment is created and nothing extra is repainted.
  static void setAnimationsEnabled(juce::Component &root, bool enabled);

  ControlMotion(juce::Component &ownerToRepaint, double initialValue);
  ~ControlMotion();
  ControlMotion(const ControlMotion &) = delete;
  ControlMotion &operator=(const ControlMotion &) = delete;

  // Continuous knob: glides only for a jump over 2 % of the range that did not
  // come from the user's hand, so drags and automation never lag. A repeat of
  // the value already shown or glided to changes nothing.
  void followContinuous(double value, double range, bool fromUser);
  // Stepped control (value = step index): every step change rotates, the
  // user's own moves too.
  void followStepped(double index);
  // Lamp brightness or colour blend, 0..1. A change mid-fade restarts from
  // the blend drawn right now.
  void fadeTo(double amount);
  // Shows the value at once, ending any glide.
  void jumpTo(double value);

  // Value to draw: the eased position while moving, otherwise `actual`.
  double drawn(double actual) const { return moving ? current : actual; }

  // Part of the owner repainted per frame; empty means the whole owner.
  void setMovingArea(juce::Rectangle<int> area) { movingArea = area; }

private:
  friend class ControlMotionClock;
  bool animates() const;
  void glide(double toValue, double duration);
  bool advance(double now);
  void finish();
  void repaintOwner();

  juce::Component &owner;
  juce::SharedResourcePointer<ControlMotionClock> clock;
  juce::Rectangle<int> movingArea;
  double start = 0.0;
  double target;
  double current = 0.0;
  double startMs = 0.0;
  double durationMs = 0.0;
  bool moving = false;
};

} // namespace analog::topbar
