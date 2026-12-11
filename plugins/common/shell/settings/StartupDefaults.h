#pragma once

#include "UserSettings.h"

#include "dsp/oversampling/OversamplingPhase.h"

#include <optional>

namespace analog::settings {

// Startup defaults shared by all plugins, stored in UserSettings under "startup.*" keys.
// Factors are stored as the factor and phases as tokens. Message thread only.
// A missing or invalid value reads as std::nullopt, so the caller keeps its built-in default.
struct StartupDefaults {
    std::optional<shared::OversamplingFactor> realtimeFactor;
    std::optional<shared::OversamplingFactor> offlineFactor;
    std::optional<shared::OversamplingPhase> phase;
    std::optional<shared::OversamplingPhase> offlinePhase;
    std::optional<int> uiScalePercent;
    std::optional<bool> gpuAcceleration;
    std::optional<bool> animations;

    static StartupDefaults load(UserSettings &settings);
    // Returns false if the file could not be written.
    bool save(UserSettings &settings) const;

    static bool isValidUiScalePercent(int percent);
};

} // namespace analog::settings
