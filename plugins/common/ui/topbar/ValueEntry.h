#pragma once

#include "TopBarFonts.h"
#include "TopBarTheme.h"
#include "ValueReadout.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <optional>

namespace analog::topbar {

// Turns typed text into a normalised value, snapped to the parameter's legal
// values and clamped to its range. The whole text must parse: an expression
// (see ExpressionParser) optionally followed by one unit (dB, %, Hz, kHz, k),
// or an exact choice label. Returns nothing otherwise, and nothing is written.
std::optional<float> parseTypedNormalised(const juce::RangedAudioParameter &parameter,
                                          const juce::String &text);

// Applies typed text to a parameter as one host gesture; invalid text does
// nothing at all.
void applyTypedText(juce::RangedAudioParameter &parameter, const juce::String &text);

// The value as shown to the user: the parameter's text plus its unit label.
juce::String displayText(const juce::RangedAudioParameter &parameter);
juce::String displayText(const juce::RangedAudioParameter &parameter, float normalised);

// The type-in field, same look as ValueReadout. Only the number is editable;
// the unit ("dB", "kHz") is drawn after it and the caret never enters it. Enter
// accepts; Esc, a click outside or losing focus cancels. The owner deletes it
// after onFinished. The accepted text is the number plus the fixed unit, unless
// the user typed a unit of their own.
class ValueEntryBox : public juce::Component {
public:
  static constexpr int height = ValueReadout::height;

  ValueEntryBox(const Theme &theme, const juce::String &currentText,
                std::function<void(bool accepted, const juce::String &text)> onFinished);
  ~ValueEntryBox() override;

  void paint(juce::Graphics &g) override;
  void resized() override;
  // Also receives every mouse press in the app, to catch clicks outside.
  void mouseDown(const juce::MouseEvent &event) override;
  // Call once the box is shown; selects the number now and again after the
  // opening click has finished.
  void focusAndSelectAll();

private:
  void layoutPair();
  void selectNumber();
  void finish(bool accepted, const juce::String &reason);

  juce::SharedResourcePointer<TopBarFonts> fonts;
  const Theme &theme;
  juce::TextEditor editor;
  juce::String unit;
  std::function<void(bool, const juce::String &)> finished;
  bool armed = false;
  int groupLeft = 0;
  float unitX = 0.0f;
  bool done = false;
};

} // namespace analog::topbar
