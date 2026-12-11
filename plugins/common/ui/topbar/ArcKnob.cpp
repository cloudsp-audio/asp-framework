#include "ArcKnob.h"
#include "InputLog.h"

namespace analog::topbar {

namespace {

constexpr float halfBox = metrics::boxHeight / 2.0f;
constexpr float arcOuterRadius = metrics::knobOuterRadius;
constexpr float zeroTickLength = 4.0f;
constexpr float zeroTickWidth = 1.0f;
constexpr double zeroTolerance = 0.005;
constexpr int dragStartDistancePx = 5;

float startAngle() {
  return juce::degreesToRadians(-metrics::knobSweepDegrees / 2.0f);
}

} // namespace

ArcKnob::ArcKnob(const Theme &themeToUse, juce::String labelText)
    : theme(themeToUse), label(std::move(labelText)) {
  setSliderStyle(juce::Slider::RotaryVerticalDrag);
  setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void ArcKnob::placeAt(float centreX) {
  arcCentreX = centreX;
  const float labelWidth =
      fonts->textWidth(Weight::regular, metrics::fontSize, label);
  const float labelEnd =
      centreX + arcOuterRadius + metrics::knobLabelGap + labelWidth;
  const int left = static_cast<int>(std::floor(centreX - halfBox));
  labelRightEdge = labelEnd;
  const int right = static_cast<int>(std::ceil(labelEnd)) + 2;
  setBounds(left, static_cast<int>(metrics::boxTop), right - left,
            static_cast<int>(metrics::boxHeight));
  const float reach = arcOuterRadius + zeroTickLength / 2.0f + 1.0f;
  motion.setMovingArea(
      juce::Rectangle<float>(centreX - reach, metrics::knobCentreY - reach,
                             reach * 2.0f, reach * 2.0f)
          .translated(-static_cast<float>(getX()), -static_cast<float>(getY()))
          .getSmallestIntegerContainer());
}

void ArcKnob::setLinkedColouring(bool linked) {
  if (linked == linkedColouring)
    return;
  linkedColouring = linked;
  linkFade.fadeTo(linked ? 1.0 : 0.0);
  repaint();
}

// Set once while the bar is built: the zero and full states change meaning, so
// they restart from the new state without a fade.
void ArcKnob::setBipolar(bool isBipolar) {
  bipolar = isBipolar;
  zeroFade.jumpTo(atZero() ? 1.0 : 0.0);
  fullFade.jumpTo(atFull() ? 1.0 : 0.0);
}

bool ArcKnob::atZero() const {
  return bipolar ? std::abs(getValue()) < zeroTolerance
                 : valueProportion() <= 0.0001;
}

bool ArcKnob::atFull() const { return !bipolar && valueProportion() >= 0.9999; }

float ArcKnob::linkBlend() const {
  return static_cast<float>(linkFade.drawn(linkedColouring ? 1.0 : 0.0));
}

float ArcKnob::zeroBlend() const {
  return static_cast<float>(zeroFade.drawn(atZero() ? 1.0 : 0.0));
}

float ArcKnob::fullBlend() const {
  return static_cast<float>(fullFade.drawn(atFull() ? 1.0 : 0.0));
}

void ArcKnob::followValueColours() {
  zeroFade.fadeTo(atZero() ? 1.0 : 0.0);
  fullFade.fadeTo(atFull() ? 1.0 : 0.0);
}

void ArcKnob::setHover(bool hovered) {
  if (hovered == hover)
    return;
  hover = hovered;
  repaint();
}

void ArcKnob::mouseEnter(const juce::MouseEvent &event) {
  juce::Slider::mouseEnter(event);
  setHover(true);
  if (onReadoutShow)
    onReadoutShow();
}

void ArcKnob::mouseExit(const juce::MouseEvent &event) {
  juce::Slider::mouseExit(event);
  setHover(false);
  if (!isMouseButtonDown() && onReadoutHide)
    onReadoutHide();
}

void ArcKnob::valueChanged() {
  motion.followContinuous(getValue(), getMaximum() - getMinimum(),
                          followsHand());
  followValueColours();
  if ((hover || gesture != nullptr) && onReadoutShow)
    onReadoutShow();
}

void ArcKnob::mouseWheelMove(const juce::MouseEvent &event,
                             const juce::MouseWheelDetails &wheel) {
  const juce::ScopedValueSetter<bool> byWheel(wheeling, true);
  juce::Slider::mouseWheelMove(event, wheel);
}

void ArcKnob::mouseDown(const juce::MouseEvent &event) {
  if (event.mods.isPopupMenu()) return;
  if (event.getNumberOfClicks() > 1) {
    ANALOG_UI_INPUT_LOG("arc double-click -> open entry");
    if (onDoubleClick)
      onDoubleClick();
    return;
  }
  const double defaultValue =
      gestureParameter != nullptr
          ? gestureParameter->convertFrom0to1(gestureParameter->getDefaultValue())
          : getMinimum();
  gesture = std::make_unique<KnobGesture>(
      KnobGesture::Config{getMinimum(), getMaximum(), defaultValue, shiftSnapStep},
      event.mods);
  gestureStarted = false;
  if (onReadoutShow)
    onReadoutShow();
}

void ArcKnob::mouseDrag(const juce::MouseEvent &event) {
  if (gesture == nullptr)
    return;
  if (!gestureStarted) {
    if (event.getDistanceFromDragStart() < dragStartDistancePx)
      return;
    beginGesture(event, KnobGesture::liveModifiers());
  }
  applyDragValue(gesture->drag(event.position.y, KnobGesture::liveModifiers()));
}

void ArcKnob::mouseUp(const juce::MouseEvent &event) {
  if (!isMouseOver() && onReadoutHide)
    onReadoutHide();
  if (gesture == nullptr)
    return;
  if (!gestureStarted && gesture->isResetClick(event.mods))
    beginGesture(event, event.mods.withFlags(juce::ModifierKeys::altModifier));
  const bool started = gestureStarted;
  gesture.reset();
  gestureStarted = false;
  if (!started)
    return;
  ANALOG_UI_INPUT_LOG("gesture end arc");
  if (gestureParameter != nullptr)
    gestureParameter->endChangeGesture();
  if (onDragEnd)
    onDragEnd();
}

void ArcKnob::modifierKeysChanged(const juce::ModifierKeys &mods) {
  juce::Slider::modifierKeysChanged(mods);
  if (gesture != nullptr && gestureStarted)
    applyDragValue(gesture->refresh(mods));
}

void ArcKnob::beginGesture(const juce::MouseEvent &event, const juce::ModifierKeys &mods) {
  gestureStarted = true;
  ANALOG_UI_INPUT_LOG("gesture start arc");
  if (onDragStart)
    onDragStart();
  if (gestureParameter != nullptr)
    gestureParameter->beginChangeGesture();
  applyDragValue(gesture->begin(getValue(), event.getMouseDownPosition().y,
                                mods));
}

void ArcKnob::applyDragValue(double value) {
  if (value != getValue())
    setValue(value, juce::sendNotificationSync);
}

void ArcKnob::paint(juce::Graphics &g) {
  const juce::Point<float> centre(arcCentreX - static_cast<float>(getX()),
                                  metrics::knobCentreY - static_cast<float>(getY()));
  paintArc(g, centre);
  paintLabel(g, centre);
}

void ArcKnob::paintBipolarArc(juce::Graphics &g, juce::Point<float> centre) {
  const float radius = metrics::knobDiameter / 2.0f;
  const double value = shownValue();
  const double extent = value < 0.0 ? -getMinimum() : getMaximum();
  const float fraction = static_cast<float>(
      juce::jlimit(-1.0, 1.0, extent > 0.0 ? value / extent : 0.0));
  const float start = startAngle();
  const juce::PathStrokeType stroke(metrics::knobStroke,
                                    juce::PathStrokeType::curved,
                                    juce::PathStrokeType::butt);

  juce::Path track;
  track.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, start, -start, true);
  g.setColour(theme.pick(theme.arcTrack, hover));
  g.strokePath(track, stroke);

  const float linked = linkBlend();
  if (std::abs(value) < zeroTolerance) {
    const float half = zeroTickLength / 2.0f;
    g.setColour(theme.pick(
        theme.arcZeroTick.interpolatedWith(theme.arcZeroTickLinked, linked),
        hover));
    g.drawLine(centre.x, centre.y - radius - half, centre.x,
               centre.y - radius + half, zeroTickWidth);
    return;
  }
  juce::Path filled;
  filled.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, 0.0f,
                       fraction * -start, true);
  g.setColour(theme.pick(
      theme.arcValue.interpolatedWith(theme.arcValueActive, linked), hover));
  g.strokePath(filled, stroke);
}

void ArcKnob::paintArc(juce::Graphics &g, juce::Point<float> centre) {
  if (bipolar) {
    paintBipolarArc(g, centre);
    return;
  }
  const float radius = metrics::knobDiameter / 2.0f;
  const float proportion = static_cast<float>(
      juce::jlimit(0.0, 1.0, valueToProportionOfLength(shownValue())));
  const bool full = proportion >= 0.9999f;
  const float fullAmount = fullBlend();
  const auto valueColour = theme.arcValue.interpolatedWith(
      theme.arcValueActive, std::max(fullAmount, linkBlend()));
  const auto trackColour =
      theme.arcTrack.interpolatedWith(theme.arcTrackFull, fullAmount);
  const float start = startAngle();
  const float end = -start;
  const juce::PathStrokeType stroke(metrics::knobStroke,
                                    juce::PathStrokeType::curved,
                                    juce::PathStrokeType::butt);

  juce::Path track;
  track.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, start, end, true);
  g.setColour(theme.pick(trackColour, hover));
  g.strokePath(track, stroke);
  if (proportion <= 0.0f || full)
    return;
  juce::Path value;
  value.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, start,
                      start + proportion * (end - start), true);
  g.setColour(theme.pick(valueColour, hover));
  g.strokePath(value, stroke);
}

void ArcKnob::paintLabel(juce::Graphics &g, juce::Point<float> centre) const {
  const float x = centre.x + arcOuterRadius + metrics::knobLabelGap;
  const float baseline = metrics::labelBaseline - static_cast<float>(getY());
  juce::GlyphArrangement glyphs;
  glyphs.addLineOfText(fonts->font(Weight::regular, metrics::fontSize), label,
                       x, baseline);
  g.setColour(theme.pick(labelColour(), hover));
  glyphs.draw(g);
}

// At rest the blends are exactly 0 or 1 and interpolatedWith returns the plain
// colour: dim at zero, active at full, active when linked (bipolar only).
juce::Colour ArcKnob::labelColour() const {
  const auto base =
      theme.knobLabel.interpolatedWith(theme.knobLabelAtZero, zeroBlend());
  if (!bipolar)
    return base.interpolatedWith(theme.knobLabelFull, fullBlend());
  return base.interpolatedWith(theme.knobLabelLinked, linkBlend());
}

} // namespace analog::topbar
