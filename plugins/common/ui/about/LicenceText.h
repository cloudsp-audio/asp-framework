#pragma once

#include <juce_core/juce_core.h>

namespace analog::about {

// The embedded licence files of the libraries this plugin uses, each under its
// library name, after the VST trademark line.
juce::String buildLicenceText();

} // namespace analog::about
