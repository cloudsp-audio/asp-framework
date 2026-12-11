#include "ProductActions.h"

#include "ProductLinks.h"

namespace analog::about {

juce::File manualFile(const juce::String &fileName) {
  if (fileName.isEmpty())
    return {};
  const auto file = juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                        .getSiblingFile(fileName);
  return file.existsAsFile() ? file : juce::File();
}

bool hasManual(const juce::String &fileName) { return manualFile(fileName) != juce::File(); }

void openManual(const juce::String &fileName) {
  if (const auto file = manualFile(fileName); file != juce::File())
    file.startAsProcess();
}

void openUrl(const juce::String &url) {
  if (url.isNotEmpty())
    juce::Process::openDocument(url, {});
}

juce::String reportLink(const juce::String &subject, const juce::String &body) {
  const juce::String base(links::reportUrl);
  if (base.isEmpty())
    return {};
  const auto encode = [](const juce::String &text) {
    const auto crlf = text.replace("\r\n", "\n").replace("\n", "\r\n");
    return juce::URL::addEscapeChars(crlf, true);
  };
  if (base.startsWithIgnoreCase("mailto:"))
    return base + "?subject=" + encode(subject) + "&body=" + encode(body);
  return base + (base.contains("?") ? "&" : "?") + "title=" + encode(subject) +
         "&body=" + encode(body);
}

} // namespace analog::about
