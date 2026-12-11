#include "TrimLinkController.h"

namespace analog::topbar {

namespace {

const char *const inputId = "x_trim_in";
const char *const outputId = "x_trim_out";

} // namespace

TrimLinkController::TrimLinkController(
    juce::AudioProcessorValueTreeState &state, ArcKnob &inputKnob,
    ArcKnob &outputKnob, IconButton &link, juce::Identifier key,
    bool defaultLinked)
    : apvts(state), input(inputKnob), output(outputKnob), linkButton(link),
      linkKey(std::move(key)), linkedByDefault(defaultLinked) {
  showLink(storedLink());
  linkButton.onClick = [this] { setLinked(!linkButton.isOn()); };
  wire(input, output, outputId);
  wire(output, input, inputId);
}

bool TrimLinkController::storedLink() const {
  return static_cast<bool>(apvts.state.getProperty(linkKey, linkedByDefault));
}

void TrimLinkController::showLink(bool linked) {
  linkButton.setOn(linked);
  input.setLinkedColouring(linked);
  output.setLinkedColouring(linked);
}

void TrimLinkController::refresh() {
  const bool stored = storedLink();
  if (stored != linkButton.isOn())
    showLink(stored);
}

void TrimLinkController::setLinked(bool linked) {
  apvts.state.setProperty(linkKey, linked, nullptr);
  showLink(linked);
  if (linked)
    mirror(input, output, outputId);
}

void TrimLinkController::wire(ArcKnob &source, ArcKnob &target,
                              const char *targetId) {
  source.onDragStart = [this, targetId] {
    dragging = true;
    if (linkButton.isOn())
      if (auto *other = apvts.getParameter(targetId))
        other->beginChangeGesture();
  };
  source.onDragEnd = [this, targetId] {
    dragging = false;
    if (linkButton.isOn())
      if (auto *other = apvts.getParameter(targetId))
        other->endChangeGesture();
  };
  source.onValueChange = [this, &source, &target, targetId] {
    mirror(source, target, targetId);
  };
}

void TrimLinkController::mirror(const ArcKnob &source, ArcKnob &target,
                                const char *targetId) {
  if (mirroring || !linkButton.isOn())
    return;
  auto *parameter = apvts.getParameter(targetId);
  if (parameter == nullptr)
    return;
  const juce::ScopedValueSetter<bool> guard(mirroring, true);
  const float mirrored = static_cast<float>(-source.getValue());
  if (!dragging)
    parameter->beginChangeGesture();
  parameter->setValueNotifyingHost(parameter->convertTo0to1(mirrored));
  if (!dragging)
    parameter->endChangeGesture();
  target.setValue(mirrored, juce::dontSendNotification);
  // The partner moves like the source: instant under a drag or the wheel, a
  // glide for an Alt reset, a typed value or anything else.
  if (source.followsHand())
    target.showValueNow();
}

} // namespace analog::topbar
