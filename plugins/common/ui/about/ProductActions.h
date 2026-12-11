#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace analog::about {

// The local manual (see ProductActions.cpp for where it is looked for); invalid File if the
// name is empty or no file is found.
juce::File manualFile(const juce::String &fileName);
// Opens the local manual if there is one, otherwise onlineUrl (nothing if that is empty).
void openManual(const juce::String &fileName, const juce::String &onlineUrl);
void openUrl(const juce::String &url);

// RFC 6068 mailto with subject and body, or a GitHub new-issue URL with title and body;
// Empty if reportUrl is empty.
juce::String reportLink(const juce::String &reportUrl, const juce::String &subject,
                        const juce::String &body);

} // namespace analog::about
