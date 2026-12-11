#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace analog::about {

// The manual next to the plugin binary; invalid File if the name is empty or the file is absent.
juce::File manualFile(const juce::String &fileName);
bool hasManual(const juce::String &fileName);
void openManual(const juce::String &fileName);
void openUrl(const juce::String &url);

// RFC 6068 mailto with subject and body, or a GitHub new-issue URL with title and body;
// Empty if reportUrl is empty.
juce::String reportLink(const juce::String &reportUrl, const juce::String &subject,
                        const juce::String &body);

} // namespace analog::about
