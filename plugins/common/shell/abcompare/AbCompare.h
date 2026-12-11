#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <utility>
#include <vector>

namespace analog::abcompare {

struct AbCompareConfig {
    // Parameters that stay global: never stored in a slot and never changed by switching.
    juce::StringArray excludedParameterIds;
    // Non-parameter state keys that belong to a slot, each with the value used when unset.
    std::vector<std::pair<juce::String, juce::var>> slotStateKeys;
    // The slotStateKeys entry holding the loaded preset's name, for presetName().
    juce::String presetNameKey;
};

// Message thread only. Two slots of the plugin's parameters, kept in the processor's own state
// tree so they are saved and restored with the session. The active slot is the live state; the
// other is stored. Slot B is unset until first selected and then equals A's live state, so it
// follows A. Contains no audio code: a switch is a burst of ordinary parameter changes, so the
// core's smoothing makes it click-free.
// Listen with addChangeListener(); the callback fires after every switch and after a session
// restore, and activeSlot() then gives the current slot.
class AbCompare final : public juce::ChangeBroadcaster {
  public:
    static constexpr int slotCount = 2;
    // Root-state property holding the active slot index; keep it out of preset files.
    static constexpr const char *activeSlotKey = "x_ab_active";
    // Root-state property: B was changed or given another preset after it became independent.
    static constexpr const char *comparisonKey = "x_ab_diverged";

    AbCompare(juce::AudioProcessorValueTreeState &state, AbCompareConfig config);

    int activeSlot() const;
    // While linked (no comparison yet) A and B are one state: switching only moves the active
    // marker and B stays unset. Once comparing, stores the live values in the active slot and
    // applies the other. Selecting the active slot or an out-of-range index does nothing.
    void select(int slot);

    // Makes B a copy of A and returns to the linked state: comparison off, B unset (follows A)
    // until B is changed. The active slot does not move; if B is active, the live state becomes
    // A's stored state first.
    void copyAToB();

    // True once B differs from A in values or preset, whichever slot is active. The first true
    // answer is stored in the state and stays true.
    bool comparisonActive();
    // Loaded preset name of a slot ("" if none); an unset B reports A's.
    juce::String presetName(int slot) const;

    // Call after the host replaced the whole state (session load).
    void stateWasReplaced();

  private:
    juce::ValueTree findSlot(int slot) const;
    juce::ValueTree slotForWriting(int slot);
    bool liveDiffersFromA() const;
    void capture(juce::ValueTree slot) const;
    void apply(const juce::ValueTree &slot) const;
    bool isSlotParameter(const juce::RangedAudioParameter &parameter) const;

    juce::AudioProcessorValueTreeState &state_;
    AbCompareConfig config_;
};

} // namespace analog::abcompare
