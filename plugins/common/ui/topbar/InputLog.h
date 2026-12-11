#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace analog::topbar::inputlog {

// Diagnostic log of mouse, readout and type-in events. Off unless the
// environment variable ANALOG_UI_INPUT_LOG names a file; when off, enabled()
// is one cached bool and nothing else runs.
bool enabled();
void write(const juce::String &line);
// Logs every mouse event the application receives (once per process).
void attachGlobalMouseLog();
juce::String describe(const juce::Component *component);

} // namespace analog::topbar::inputlog

#define ANALOG_UI_INPUT_LOG(expression)                                       \
  do {                                                                        \
    if (analog::topbar::inputlog::enabled())                                  \
      analog::topbar::inputlog::write(expression);                            \
  } while (false)
