#include "AbCompare.h"

#include <algorithm>

namespace analog::abcompare {

namespace {

const juce::Identifier slotType{"x_ab_slot"};
const juce::Identifier slotIndexKey{"x_ab_slot_index"};
constexpr int decimals = 9;

} // namespace

AbCompare::AbCompare(juce::AudioProcessorValueTreeState &state, AbCompareConfig config)
    : state_(state), config_(std::move(config)) {}

int AbCompare::activeSlot() const {
    const int stored = static_cast<int>(state_.state.getProperty(activeSlotKey, 0));
    return std::clamp(stored, 0, slotCount - 1);
}

bool AbCompare::isSlotParameter(const juce::RangedAudioParameter &parameter) const {
    return !config_.excludedParameterIds.contains(parameter.paramID);
}

juce::ValueTree AbCompare::findSlot(int slot) const {
    for (const auto child : state_.state)
        if (child.hasType(slotType) && static_cast<int>(child.getProperty(slotIndexKey)) == slot)
            return child;
    return {};
}

juce::ValueTree AbCompare::slotForWriting(int slot) {
    auto existing = findSlot(slot);
    if (existing.isValid())
        return existing;
    juce::ValueTree created(slotType);
    created.setProperty(slotIndexKey, slot, nullptr);
    state_.state.appendChild(created, nullptr);
    return created;
}

void AbCompare::capture(juce::ValueTree slot) const {
    for (auto *parameter : state_.processor.getParameters())
        if (const auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(parameter);
            ranged != nullptr && isSlotParameter(*ranged))
            slot.setProperty(juce::Identifier(ranged->paramID),
                             juce::String(static_cast<double>(
                                              ranged->convertFrom0to1(ranged->getValue())),
                                          decimals),
                             nullptr);
    for (const auto &[key, fallback] : config_.slotStateKeys)
        slot.setProperty(juce::Identifier(key), state_.state.getProperty(key, fallback), nullptr);
}

// State keys go first so a trim-link change is in place before the trims move.
void AbCompare::apply(const juce::ValueTree &slot) const {
    for (const auto &[key, fallback] : config_.slotStateKeys)
        state_.state.setProperty(key, slot.getProperty(juce::Identifier(key), fallback), nullptr);
    for (auto *parameter : state_.processor.getParameters()) {
        auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(parameter);
        if (ranged == nullptr || !isSlotParameter(*ranged))
            continue;
        const juce::Identifier property(ranged->paramID);
        const float target = juce::jlimit(
            0.0f, 1.0f,
            slot.hasProperty(property)
                ? ranged->convertTo0to1(static_cast<float>(static_cast<double>(slot[property])))
                : ranged->getDefaultValue());
        // Owner decision G13: unchanged parameters send the host no gesture or value.
        if (ranged->getValue() == ranged->convertTo0to1(ranged->convertFrom0to1(target)))
            continue;
        ranged->beginChangeGesture();
        ranged->setValueNotifyingHost(target);
        ranged->endChangeGesture();
    }
}

void AbCompare::select(int slot) {
    JUCE_ASSERT_MESSAGE_THREAD
    const int leaving = activeSlot();
    if (slot == leaving || slot < 0 || slot >= slotCount)
        return;
    const bool comparing = comparisonActive();
    if (!comparing) {
        capture(slotForWriting(0));
    } else {
        capture(slotForWriting(leaving));
        if (const auto entering = findSlot(slot); entering.isValid())
            apply(entering);
    }
    state_.state.setProperty(activeSlotKey, slot, nullptr);
    sendChangeMessage();
}

void AbCompare::copyAToB() {
    JUCE_ASSERT_MESSAGE_THREAD
    if (comparisonActive() && activeSlot() == 1)
        if (const auto storedA = findSlot(0); storedA.isValid())
            apply(storedA);
    capture(slotForWriting(0));
    if (const auto b = findSlot(1); b.isValid())
        state_.state.removeChild(b, nullptr);
    state_.state.removeProperty(comparisonKey, nullptr);
    sendChangeMessage();
}

bool AbCompare::liveDiffersFromA() const {
    juce::ValueTree live(slotType);
    live.setProperty(slotIndexKey, 0, nullptr);
    capture(live);
    return !live.isEquivalentTo(findSlot(0));
}

bool AbCompare::comparisonActive() {
    if (static_cast<bool>(state_.state.getProperty(comparisonKey, false)))
        return true;
    if (activeSlot() != 1 || !liveDiffersFromA())
        return false;
    state_.state.setProperty(comparisonKey, true, nullptr);
    return true;
}

juce::String AbCompare::presetName(int slot) const {
    const auto stored = slot == activeSlot() ? juce::ValueTree() : findSlot(slot);
    const auto &source = stored.isValid() ? stored : state_.state;
    return source.getProperty(juce::Identifier(config_.presetNameKey)).toString();
}

void AbCompare::stateWasReplaced() { sendChangeMessage(); }

} // namespace analog::abcompare
