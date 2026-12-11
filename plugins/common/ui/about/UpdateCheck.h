#pragma once

#include <juce_events/juce_events.h>

#include <functional>
#include <memory>

namespace analog::about {

struct UpdateResult {
  enum class Kind { newer, latest, noRelease, unreachable };
  Kind kind = Kind::unreachable;
  // The newest published version, without a leading "v" (newer, latest).
  juce::String version;
  // The release page for newer; the releases list otherwise.
  juce::String page;
};

// Negative, zero or positive like strcmp; "v1.2.0", "1.2" and "1.2.0-beta" compare as 1.2.0.
int compareVersions(const juce::String &a, const juce::String &b);

// The REST address of the newest release of a github.com repository; empty for other URLs.
juce::String latestReleaseApiUrl(const juce::String &repositoryUrl);

UpdateResult interpretLatestRelease(int httpStatus, const juce::String &body,
                                    const juce::String &runningVersion,
                                    const juce::String &repositoryUrl);

// Asks GitHub on its own thread as soon as it is made and calls onResult later on the
// message thread (never after destruction). Reads one small JSON answer; never downloads
// or installs anything. Destroying it cancels the request and joins the thread, so the
// owner (the editor) never leaves a thread running past its own lifetime.
class UpdateChecker : private juce::Thread, private juce::AsyncUpdater {
public:
  UpdateChecker(const juce::String &repositoryUrl, const juce::String &runningVersion,
                std::function<void(const UpdateResult &)> onResult);
  ~UpdateChecker() override;

private:
  void run() override;
  void handleAsyncUpdate() override;

  const juce::String repositoryUrl;
  const juce::String runningVersion;
  const std::function<void(const UpdateResult &)> onResult;
  // Made before the thread starts and kept until it has stopped, so cancel() is safe.
  std::unique_ptr<juce::WebInputStream> stream;
  UpdateResult result;
};

} // namespace analog::about
