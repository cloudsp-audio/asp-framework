#pragma once

#include <functional>

// UI-side copy of the oversampling status. The shell fills it from
// analog::shared::OversamplingStatusSnapshot; factors are the multipliers 1, 2, 4, ...
struct OversamplingDiagnosticsView {
  int realtimeLatencySamples = 0;
  bool offlinePassRunning = false;
  double lastOfflinePassSeconds = 0.0;
  int lastOfflinePassFactor = 1;
  bool hasOfflinePass = false;
};

using OversamplingDiagnosticsProvider =
    std::function<OversamplingDiagnosticsView()>;
