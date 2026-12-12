#include "UpdateCheck.h"

#include <algorithm>

namespace analog::about {

namespace {

constexpr int timeoutMs = 6000;
// A cancelled request returns at once; this only bounds a stuck network call.
constexpr int stopWaitMs = 2000;
constexpr int httpOk = 200;
constexpr int httpNotFound = 404;

// JUCE loads libcurl on first use on Linux and crashes if it is missing, so look for it first.
bool networkAvailable() {
#if JUCE_LINUX
  juce::DynamicLibrary curl;
  for (const auto *name : {"libcurl.so", "libcurl.so.4", "libcurl.so.3", "libcurl-gnutls.so.4",
                           "libcurl-gnutls.so.3"})
    if (curl.open(name))
      return true;
  return false;
#else
  return true;
#endif
}

juce::Array<int> versionNumbers(const juce::String &version) {
  const auto digits =
      version.trim().trimCharactersAtStart("vV").upToFirstOccurrenceOf("-", false, false);
  juce::Array<int> numbers;
  for (const auto &part : juce::StringArray::fromTokens(digits, ".", {}))
    numbers.add(part.getIntValue());
  return numbers;
}

juce::String trimmedRepository(const juce::String &repositoryUrl) {
  auto url = repositoryUrl.trim();
  while (url.endsWithChar('/'))
    url = url.dropLastCharacters(1);
  return url.endsWithIgnoreCase(".git") ? url.dropLastCharacters(4) : url;
}

} // namespace

int compareVersions(const juce::String &a, const juce::String &b) {
  const auto left = versionNumbers(a);
  const auto right = versionNumbers(b);
  for (int i = 0; i < std::max(left.size(), right.size()); ++i) {
    const int difference = left[i] - right[i];
    if (difference != 0)
      return difference;
  }
  return 0;
}

juce::String latestReleaseApiUrl(const juce::String &repositoryUrl) {
  const auto path =
      trimmedRepository(repositoryUrl).fromFirstOccurrenceOf("://github.com/", false, true);
  const auto parts = juce::StringArray::fromTokens(path, "/", {});
  if (parts.size() != 2 || parts[0].isEmpty() || parts[1].isEmpty())
    return {};
  return "https://api.github.com/repos/" + parts[0] + "/" + parts[1] + "/releases/latest";
}

UpdateResult interpretLatestRelease(int httpStatus, const juce::String &body,
                                    const juce::String &runningVersion,
                                    const juce::String &repositoryUrl) {
  const auto repository = trimmedRepository(repositoryUrl);
  UpdateResult result;
  result.page = repository + "/releases";
  if (httpStatus == httpNotFound) {
    result.kind = UpdateResult::Kind::noRelease;
    return result;
  }
  const auto json = juce::JSON::parse(body);
  const auto tag = json.getProperty("tag_name", {}).toString().trim();
  if (httpStatus != httpOk || tag.isEmpty() || versionNumbers(tag).isEmpty()) {
    result.kind = UpdateResult::Kind::unreachable;
    return result;
  }
  result.version = tag.trimCharactersAtStart("vV");
  if (compareVersions(tag, runningVersion) <= 0) {
    result.kind = UpdateResult::Kind::latest;
    return result;
  }
  result.kind = UpdateResult::Kind::newer;
  // Only a page of this repository is opened, whatever the answer says.
  const auto htmlUrl = json.getProperty("html_url", {}).toString();
  result.page =
      htmlUrl.startsWith(repository + "/releases/") ? htmlUrl : repository + "/releases/latest";
  return result;
}

UpdateChecker::UpdateChecker(const juce::String &repository, const juce::String &version,
                             std::function<void(const UpdateResult &)> callback)
    : juce::Thread("Update check"), repositoryUrl(repository), runningVersion(version),
      onResult(std::move(callback)) {
  if (const auto apiUrl = latestReleaseApiUrl(repositoryUrl); apiUrl.isNotEmpty() && networkAvailable()) {
    stream = std::make_unique<juce::WebInputStream>(juce::URL(apiUrl), false);
    stream->withConnectionTimeout(timeoutMs);
  }
  if (!startThread())
    run();
}

UpdateChecker::~UpdateChecker() {
  signalThreadShouldExit();
  if (stream != nullptr)
    stream->cancel();
  stopThread(stopWaitMs);
  cancelPendingUpdate();
}

void UpdateChecker::run() {
  int status = 0;
  juce::String body;
  if (stream != nullptr && stream->connect(nullptr)) {
    status = stream->getStatusCode();
    body = stream->readEntireStreamAsString();
  }
  if (threadShouldExit())
    return;
  result = interpretLatestRelease(status, body, runningVersion, repositoryUrl);
  triggerAsyncUpdate();
}

void UpdateChecker::handleAsyncUpdate() {
  if (onResult)
    onResult(result);
}

} // namespace analog::about
