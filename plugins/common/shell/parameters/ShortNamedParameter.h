#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <utility>

namespace analog::parameters {

struct ShortNames {
    juce::String eight;
    juce::String four;
};

// A JUCE parameter that answers narrow host displays with explicit short names instead of a
// truncated full name.
template <typename Base> class ShortNamed final : public Base {
  public:
    template <typename... Args>
    explicit ShortNamed(ShortNames shortNames, Args &&...args)
        : Base(std::forward<Args>(args)...), shortNames_(std::move(shortNames)) {}

    juce::String getName(int maximumLength) const override {
        for (const auto *candidate : {&this->name, &shortNames_.eight, &shortNames_.four})
            if (candidate->length() <= maximumLength)
                return *candidate;
        return shortNames_.four.substring(0, maximumLength);
    }

  private:
    ShortNames shortNames_;
};

} // namespace analog::parameters
