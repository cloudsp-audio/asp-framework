#include "ProductActions.h"

#include "settings/UserSettings.h"

namespace analog::about {

// Next to the plugin binary, then in a bundle's Contents/Resources folder, then in the
// per-user settings folder the installer fills; the name as given, then with .pdf and .html.
juce::File manualFile(const juce::String &fileName) {
  if (fileName.isEmpty())
    return {};
  const auto binaryFolder =
      juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
  juce::Array<juce::File> folders{binaryFolder};
  if (binaryFolder.getParentDirectory().getFileName() == "Contents")
    folders.add(binaryFolder.getSiblingFile("Resources"));
  folders.add(settings::UserSettings::defaultFile().getParentDirectory());
  const auto stem = fileName.containsChar('.')
                        ? fileName.upToLastOccurrenceOf(".", false, false)
                        : fileName;
  for (const auto &folder : folders)
    for (const auto &name : {fileName, stem + ".pdf", stem + ".html"})
      if (const auto file = folder.getChildFile(name); file.existsAsFile())
        return file;
  return {};
}

void openManual(const juce::String &fileName, const juce::String &onlineUrl) {
  if (const auto file = manualFile(fileName); file != juce::File())
    file.startAsProcess();
  else
    openUrl(onlineUrl);
}

void openUrl(const juce::String &url) {
  if (url.isNotEmpty())
    juce::Process::openDocument(url, {});
}

juce::String reportLink(const juce::String &base, const juce::String &subject,
                        const juce::String &body) {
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
