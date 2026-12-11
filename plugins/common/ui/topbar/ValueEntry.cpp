#include "ValueEntry.h"

#include "ExpressionParser.h"
#include "InputLog.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace analog::topbar {

namespace {

struct NumberWithUnit {
  double value = 0.0;
  bool hasUnit = false;
};

std::optional<NumberWithUnit> numberWithUnit(const juce::String &text) {
  const auto trimmed = text.trim();
  int end = 0;
  while (end < trimmed.length() &&
         juce::String("+-.0123456789").containsChar(trimmed[end]))
    ++end;
  const auto digits = trimmed.substring(0, end);
  if (!digits.containsAnyOf("0123456789"))
    return std::nullopt;
  const auto unit = trimmed.substring(end).trim().toLowerCase();
  NumberWithUnit result;
  result.value = digits.getDoubleValue();
  result.hasUnit = unit.isNotEmpty();
  if (unit.startsWith("k"))
    result.value *= 1000.0;
  return result;
}

// The whole input must be one expression, optionally followed by one known
// unit (dB, %, Hz, kHz, k); anything else is rejected. A unit starting with k multiplies the result by 1000 ("10k", "10 kHz").
std::optional<NumberWithUnit> evaluateEntry(const juce::String &text, double current) {
  auto body = text.trim();
  int unitStart = body.length();
  while (unitStart > 0 && (juce::CharacterFunctions::isLetter(body[unitStart - 1]) ||
                           body[unitStart - 1] == '%' || body[unitStart - 1] == ' '))
    --unitStart;
  const auto unit = body.substring(unitStart).trim().toLowerCase();
  if (!juce::StringArray{"", "db", "%", "hz", "khz", "k"}.contains(unit))
    return std::nullopt;
  const auto value = evaluateExpression(body.substring(0, unitStart), current);
  if (!value)
    return std::nullopt;
  NumberWithUnit result;
  result.value = unit.startsWith("k") ? *value * 1000.0 : *value;
  result.hasUnit = unit.isNotEmpty();
  return result;
}

double displayedNumber(const juce::RangedAudioParameter &parameter) {
  const auto shown = parameter.getText(parameter.getValue(), 0).trim();
  int end = 0;
  while (end < shown.length() &&
         juce::String("+-.0123456789").containsChar(shown[end]))
    ++end;
  return shown.substring(0, end).getDoubleValue();
}

double distance(double a, double b) {
  if (a > 0.0 && b > 0.0)
    return std::abs(std::log(a / b));
  return std::abs(a - b);
}

int nearestChoice(const juce::StringArray &choices, const juce::String &text,
                  double current) {
  const int exact = choices.indexOf(text.trim(), true);
  if (exact >= 0)
    return exact;
  const auto typed = evaluateEntry(text, current);
  if (!typed)
    return -1;
  std::vector<double> candidates{typed->value};
  if (!typed->hasUnit)
    candidates.push_back(typed->value * 1000.0);

  int best = -1;
  double bestDistance = std::numeric_limits<double>::max();
  for (int index = 0; index < choices.size(); ++index) {
    const auto label = numberWithUnit(choices[index]);
    if (!label)
      continue;
    for (const double candidate : candidates) {
      const double gap = distance(label->value, candidate);
      if (gap < bestDistance) {
        bestDistance = gap;
        best = index;
      }
    }
  }
  return best;
}

} // namespace

std::optional<float> parseTypedNormalised(const juce::RangedAudioParameter &parameter,
                                          const juce::String &text) {
  const double current = displayedNumber(parameter);
  if (const auto *choice = dynamic_cast<const juce::AudioParameterChoice *>(&parameter)) {
    const int index = nearestChoice(choice->choices, text, current);
    if (index < 0)
      return std::nullopt;
    return parameter.convertTo0to1(static_cast<float>(index));
  }
  const auto value = evaluateEntry(text, current);
  if (!value)
    return std::nullopt;
  float normalised = parameter.convertTo0to1(static_cast<float>(value->value));
  normalised = juce::jlimit(0.0f, 1.0f, normalised);
  return parameter.convertTo0to1(parameter.convertFrom0to1(normalised));
}

void applyTypedText(juce::RangedAudioParameter &parameter, const juce::String &text) {
  const auto normalised = parseTypedNormalised(parameter, text);
  if (!normalised)
    return;
  parameter.beginChangeGesture();
  parameter.setValueNotifyingHost(*normalised);
  parameter.endChangeGesture();
}

juce::String displayText(const juce::RangedAudioParameter &parameter) {
  return displayText(parameter, parameter.getValue());
}

juce::String displayText(const juce::RangedAudioParameter &parameter, float normalised) {
  const auto number = parameter.getText(normalised, 0);
  const auto label = parameter.getLabel();
  if (label.isEmpty() || number.endsWithIgnoreCase(label))
    return number;
  return label == "%" ? number + label : number + " " + label;
}

namespace {

// The caret is 2 px wide; it needs room right of the last digit only.
constexpr int caretRoom = 2;

bool endsWithUnit(const juce::String &text) {
  const auto last = text.trim().getLastCharacter();
  return juce::CharacterFunctions::isLetter(last) || last == '%';
}

} // namespace

ValueEntryBox::ValueEntryBox(
    const Theme &themeToUse, const juce::String &currentText,
    std::function<void(bool, const juce::String &)> onFinished)
    : theme(themeToUse), finished(std::move(onFinished)) {
  int end = 0;
  while (end < currentText.length() &&
         juce::String("+-.0123456789").containsChar(currentText[end]))
    ++end;
  const bool hasNumber = end > 0;
  unit = hasNumber ? currentText.substring(end).trim() : juce::String();

  const auto font = fonts->font(Weight::regular, metrics::fontSize);
  editor.setMultiLine(false);
  editor.setJustification(juce::Justification::centredLeft);
  editor.setBorder({});
  editor.setIndents(0, 0);
  editor.setScrollbarsShown(false);
  editor.setSelectAllWhenFocused(true);
  editor.setFont(font);
  editor.setColour(juce::TextEditor::backgroundColourId, theme.entryFieldBackground);
  editor.setColour(juce::TextEditor::outlineColourId, theme.entryFieldOutline);
  editor.setColour(juce::TextEditor::focusedOutlineColourId, theme.entryFieldOutline);
  editor.setColour(juce::TextEditor::textColourId, theme.entryText);
  editor.setColour(juce::CaretComponent::caretColourId, theme.entryCaret);
  editor.setColour(juce::TextEditor::highlightColourId, theme.entrySelection);
  editor.setColour(juce::TextEditor::highlightedTextColourId, theme.entrySelectedText);
  editor.setText(hasNumber ? currentText.substring(0, end) : currentText, false);
  editor.onReturnKey = [this] { finish(true, "enter"); };
  editor.onEscapeKey = [this] { finish(false, "esc"); };
  editor.onFocusLost = [this] {
    const auto *now = juce::Component::getCurrentlyFocusedComponent();
    finish(false, "focus lost to " + inputlog::describe(now));
  };
  editor.onTextChange = [this] { layoutPair(); };
  addAndMakeVisible(editor);
  juce::Desktop::getInstance().addGlobalMouseListener(this);
  ANALOG_UI_INPUT_LOG("box open text='" + currentText + "'");
}

ValueEntryBox::~ValueEntryBox() {
  juce::Desktop::getInstance().removeGlobalMouseListener(this);
}

void ValueEntryBox::resized() { layoutPair(); }

// Number, one space and unit form one group, centred like the readout text.
// The editor is as wide as its text plus caret room on the right; the unit
// starts one space after the text, so the caret room sits inside that space.
void ValueEntryBox::layoutPair() {
  const auto width = [this](const juce::String &t) {
    return fonts->textWidth(Weight::regular, metrics::fontSize, t);
  };
  const float textWidth = std::max(width(editor.getText()), width("0"));
  const float unitWidth = unit.isEmpty() ? 0.0f : width(" ") + width(unit);
  const float left = (static_cast<float>(getWidth()) - textWidth - unitWidth) / 2.0f;
  groupLeft = juce::roundToInt(left);
  unitX = groupLeft + static_cast<float>(std::ceil(textWidth)) + width(" ");
  editor.setBounds(groupLeft, 0, juce::roundToInt(std::ceil(textWidth)) + caretRoom,
                   getHeight());
  repaint();
}

void ValueEntryBox::paint(juce::Graphics &g) {
  g.fillAll(theme.entryFill);
  if (unit.isEmpty())
    return;
  g.setColour(theme.entryUnitText);
  g.setFont(fonts->font(Weight::regular, metrics::fontSize));
  g.drawText(unit, juce::roundToInt(unitX), 0, getWidth() - juce::roundToInt(unitX),
             getHeight(), juce::Justification::centredLeft, false);
}

// The box hears the whole app's mouse presses; only clicks outside cancel.
// The press that opened the box reaches this listener too, still inside the
// knob's mouseDown, so clicks count only once the box is armed (after the
// opening message has finished). Message timestamps cannot tell them apart:
// they run ahead of the wall clock by up to a timer tick.
// The editor itself never hears the knob's opening double-click, which is
// what used to select just the text after the '.'.
void ValueEntryBox::mouseDown(const juce::MouseEvent &event) {
  const bool inside = event.eventComponent == this || isParentOf(event.eventComponent);
  ANALOG_UI_INPUT_LOG(juce::String("box sees mouseDown inside=") + (inside ? "1" : "0") +
                   " evTime=" + juce::String(event.eventTime.toMilliseconds() % 100000) +
                   " armed=" + juce::String(armed ? 1 : 0));
  if (inside)
    editor.grabKeyboardFocus();
  else if (armed)
    finish(false, "outside click on " + inputlog::describe(event.eventComponent));
}

// Selects forwards so the caret ends after the last digit; JUCE's selectAll
// leaves it at the start, where it would cover a leading minus sign.
void ValueEntryBox::selectNumber() {
  editor.moveCaretToStartOfLine(false);
  editor.moveCaretToEnd(true);
}

void ValueEntryBox::focusAndSelectAll() {
  editor.grabKeyboardFocus();
  selectNumber();
  ANALOG_UI_INPUT_LOG(juce::String("box focus requested, has focus=") +
                   (editor.hasKeyboardFocus(false) ? "1" : "0"));
  const juce::Component::SafePointer<ValueEntryBox> self(this);
  juce::MessageManager::callAsync([self] {
    if (self == nullptr)
      return;
    self->armed = true;
    if (!self->done)
      self->selectNumber();
  });
}

void ValueEntryBox::finish(bool accepted, const juce::String &reason) {
  if (done)
    return;
  done = true;
  ANALOG_UI_INPUT_LOG("box close accepted=" + juce::String(accepted ? 1 : 0) + " reason=" + reason);
  if (!finished)
    return;
  auto text = editor.getText();
  if (unit.isNotEmpty() && !endsWithUnit(text))
    text += " " + unit;
  finished(accepted, text);
}

} // namespace analog::topbar
