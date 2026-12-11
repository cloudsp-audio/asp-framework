#include "ControlMotion.h"

#include <algorithm>
#include <cmath>

namespace analog::topbar {

namespace {

constexpr double continuousMs = 150.0;
constexpr double continuousJumpFraction = 0.02;
constexpr double oneStepMs = 80.0;
constexpr double extraStepMs = 15.0;
constexpr double longestStepMs = 140.0;
constexpr double fadeMs = 100.0;

double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

double easeOut(double t) {
  const double remaining = 1.0 - t;
  return 1.0 - remaining * remaining * remaining;
}

// Set on the editor; every control inside it reads it before it moves.
const juce::Identifier &animationsOffProperty() {
  static const juce::Identifier id{"aspAnimationsOff"};
  return id;
}

} // namespace

void ControlMotionClock::add(ControlMotion &motion) {
  moving.push_back(&motion);
  if (host == nullptr)
    attachTo(&motion.owner);
}

void ControlMotionClock::attachTo(juce::Component *newHost) {
  host = newHost;
  vblank = host != nullptr
               ? juce::VBlankAttachment(host, [this](double) { tick(); })
               : juce::VBlankAttachment();
}

void ControlMotionClock::remove(ControlMotion &motion) {
  const auto found = std::find(moving.begin(), moving.end(), &motion);
  if (found != moving.end()) {
    *found = moving.back();
    moving.pop_back();
  }
  if (host == &motion.owner || moving.empty())
    refreshHost();
}

void ControlMotionClock::finishInside(const juce::Component &root) {
  for (auto i = moving.size(); i-- > 0;) {
    auto &owner = moving[i]->owner;
    if (&owner != &root && !root.isParentOf(&owner))
      continue;
    moving[i]->finish();
    moving[i] = moving.back();
    moving.pop_back();
  }
  refreshHost();
}

void ControlMotionClock::tick() {
  const double now = nowMs();
  bool hostFinished = false;
  for (auto i = moving.size(); i-- > 0;) {
    if (moving[i]->advance(now))
      continue;
    hostFinished = hostFinished || &moving[i]->owner == host;
    moving[i] = moving.back();
    moving.pop_back();
  }
  if (hostFinished || moving.empty())
    triggerAsyncUpdate();
}

void ControlMotionClock::refreshHost() {
  cancelPendingUpdate();
  juce::Component *next = moving.empty() ? nullptr : &moving.front()->owner;
  if (next != host)
    attachTo(next);
}

void ControlMotion::setAnimationsEnabled(juce::Component &root, bool enabled) {
  auto &properties = root.getProperties();
  const bool wasOff = static_cast<bool>(properties[animationsOffProperty()]);
  properties.set(animationsOffProperty(), !enabled);
  if (!enabled && !wasOff)
    juce::SharedResourcePointer<ControlMotionClock>()->finishInside(root);
}

ControlMotion::ControlMotion(juce::Component &ownerToRepaint,
                             double initialValue)
    : owner(ownerToRepaint), target(initialValue) {}

ControlMotion::~ControlMotion() { clock->remove(*this); }

bool ControlMotion::animates() const {
  if (!owner.isShowing())
    return false;
  for (auto *c = &owner; c != nullptr; c = c->getParentComponent())
    if (static_cast<bool>(c->getProperties()[animationsOffProperty()]))
      return false;
  return true;
}

void ControlMotion::followContinuous(double value, double range,
                                     bool fromUser) {
  if (value == target)
    return;
  const double step = std::abs(value - target);
  if (fromUser || step <= continuousJumpFraction * range || !animates())
    jumpTo(value);
  else
    glide(value, continuousMs);
}

void ControlMotion::followStepped(double index) {
  if (index == target)
    return;
  if (!animates()) {
    jumpTo(index);
    return;
  }
  const double steps = std::max(1.0, std::abs(index - drawn(target)));
  glide(index,
        std::min(oneStepMs + extraStepMs * (steps - 1.0), longestStepMs));
}

void ControlMotion::fadeTo(double amount) {
  if (amount == target)
    return;
  if (animates())
    glide(amount, fadeMs);
  else
    jumpTo(amount);
}

void ControlMotion::jumpTo(double value) {
  target = value;
  if (!moving)
    return;
  moving = false;
  clock->remove(*this);
}

// A new value mid-glide starts again from the position drawn right now.
void ControlMotion::glide(double toValue, double duration) {
  start = drawn(target);
  current = start;
  target = toValue;
  startMs = nowMs();
  durationMs = duration;
  if (!moving) {
    moving = true;
    clock->add(*this);
  }
}

bool ControlMotion::advance(double now) {
  const double t = (now - startMs) / durationMs;
  moving = t < 1.0;
  current = moving ? start + (target - start) * easeOut(std::max(0.0, t))
                   : target;
  repaintOwner();
  return moving;
}

void ControlMotion::finish() {
  moving = false;
  current = target;
  repaintOwner();
}

void ControlMotion::repaintOwner() {
  if (movingArea.isEmpty())
    owner.repaint();
  else
    owner.repaint(movingArea);
}

} // namespace analog::topbar
