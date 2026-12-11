#pragma once

#include "ControlMotion.h"
#include "KnobGesture.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include "TopBarFonts.h"
#include "TopBarTheme.h"

#include <functional>
#include <memory>

namespace analog::topbar {

// 22 px arc knob with its label to the right. A juce::Slider so parameter
// attachments, gestures, drag, wheel and double-click reset come for free.
// Value jumps not made by the hand glide; colour changes from the link, zero
// and full states fade. Hover stays instant.
class ArcKnob : public juce::Slider {
public:
  ArcKnob(const Theme &theme, juce::String labelText);

  // Centre of the arc in the parent's coordinates; sizes the component to
  // the arc plus its label.
  void placeAt(float centreX);
  // Right edge of the label in the parent's coordinates, after placeAt.
  float centreX() const { return arcCentreX; }
  float labelRight() const { return labelRightEdge; }
  void setLinkedColouring(bool linked);
  // Zero at the top centre; the arc fills from there toward the value.
  void setBipolar(bool isBipolar);

  // Double-click asks the owner for a typed value. Drag rules: KnobGesture.
  std::function<void()> onDoubleClick;

  // Gives the knob its host gesture and default for Alt-reset.
  void setGestureParameter(juce::RangedAudioParameter *parameter) {
    gestureParameter = parameter;
  }

  // Hover or drag shows the value readout; the owner draws it.
  std::function<void()> onReadoutShow;
  std::function<void()> onReadoutHide;

  juce::RangedAudioParameter *hostParameter() const { return gestureParameter; }
  bool isHovered() const { return hover; }
  void setShiftSnapStep(double step) { shiftSnapStep = step; }
  // Ends any glide: for values that follow the user's hand on another knob.
  void showValueNow() { motion.jumpTo(getValue()); repaint(); }
  // True while the value comes from a live drag or the wheel (not an Alt
  // reset): such changes are drawn at once.
  bool followsHand() const {
    return (gestureStarted && gesture != nullptr && !gesture->holdsDefault()) ||
           wheeling;
  }

  void paint(juce::Graphics &g) override;
  void valueChanged() override;
  void mouseWheelMove(const juce::MouseEvent &event,
                      const juce::MouseWheelDetails &wheel) override;
  void mouseDown(const juce::MouseEvent &event) override;
  void mouseDrag(const juce::MouseEvent &event) override;
  void mouseUp(const juce::MouseEvent &event) override;
  void modifierKeysChanged(const juce::ModifierKeys &mods) override;
  // Slider's own double-click reset (switched on by the parameter attachment)
  // must not run: double-click means type-in.
  void mouseDoubleClick(const juce::MouseEvent &) override {}
  void mouseEnter(const juce::MouseEvent &event) override;
  void mouseExit(const juce::MouseEvent &event) override;

private:
  void setHover(bool hovered);
  void paintArc(juce::Graphics &g, juce::Point<float> centre);
  void paintBipolarArc(juce::Graphics &g, juce::Point<float> centre);
  void paintLabel(juce::Graphics &g, juce::Point<float> centre) const;
  juce::Colour labelColour() const;
  double shownValue() const { return motion.drawn(getValue()); }
  double valueProportion() const {
    return (getValue() - getMinimum()) / (getMaximum() - getMinimum());
  }
  bool atZero() const;
  bool atFull() const;
  // 0..1 blends toward the linked, zero and full colours: exactly 0 or 1 at
  // rest, so a still knob draws the same colours as without motion.
  float linkBlend() const;
  float zeroBlend() const;
  float fullBlend() const;
  void followValueColours();

  void beginGesture(const juce::MouseEvent &event, const juce::ModifierKeys &mods);
  void applyDragValue(double value);

  const Theme &theme;
  juce::RangedAudioParameter *gestureParameter = nullptr;
  std::unique_ptr<KnobGesture> gesture;
  bool gestureStarted = false;
  double shiftSnapStep = 0.0;
  juce::SharedResourcePointer<TopBarFonts> fonts;
  juce::String label;
  float arcCentreX = 0.0f;
  float labelRightEdge = 0.0f;
  bool bipolar = false;
  bool linkedColouring = false;
  bool hover = false;
  bool wheeling = false;
  ControlMotion motion{*this, 0.0};
  ControlMotion linkFade{*this, 0.0};
  ControlMotion zeroFade{*this, 0.0};
  ControlMotion fullFade{*this, 0.0};
};

} // namespace analog::topbar
