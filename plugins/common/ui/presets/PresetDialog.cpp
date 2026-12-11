#include "PresetDialog.h"

#include <algorithm>
#include <cmath>

namespace analog::presets {

namespace {

constexpr int pad = 14;
constexpr int titleHeight = 22;
constexpr int labelHeight = 16;
constexpr int fieldHeight = 24;
constexpr int gap = 8;
constexpr int buttonHeight = 28;
constexpr int buttonWidth = 84;
constexpr int buttonTextMargin = 16;
constexpr float bodyFontSize = 14.0f;
constexpr float titleFontSize = 16.0f;
const char *const forbiddenNameCharacters = "\\/:*?\"<>|";

juce::AttributedString questionText(const juce::String &text,
                                    const topbar::Theme &theme) {
  juce::AttributedString result;
  result.append(text, PresetLookAndFeel::font(topbar::Weight::regular, bodyFontSize), theme.dialogText);
  result.setWordWrap(juce::AttributedString::byWord);
  return result;
}

juce::AttributedString titleText(const juce::String &text,
                                 const topbar::Theme &theme) {
  juce::AttributedString result;
  result.append(text, PresetLookAndFeel::font(topbar::Weight::bold, titleFontSize),
                theme.dialogTitle);
  result.setWordWrap(juce::AttributedString::byWord);
  result.setJustification(juce::Justification::centredLeft);
  return result;
}

int wrappedHeight(const juce::AttributedString &text) {
  juce::TextLayout layout;
  layout.createLayout(text, static_cast<float>(PresetDialog::width - 2 * pad));
  return static_cast<int>(std::ceil(layout.getHeight()));
}

void styleField(juce::TextEditor &field, const juce::String &placeholder,
                const topbar::Theme &theme) {
  field.setMultiLine(false);
  field.setFont(PresetLookAndFeel::font(topbar::Weight::regular, bodyFontSize));
  if (placeholder.isNotEmpty())
    field.setTextToShowWhenEmpty(placeholder, theme.fieldPlaceholder);
  field.setSelectAllWhenFocused(true);
}

juce::String quoted(const juce::String &text) { return "\"" + text + "\""; }

} // namespace

PresetDialog::PresetDialog(const topbar::Theme &themeToUse,
                           const juce::String &titleText,
                           const juce::String &questionTextValue, bool form)
    : theme(themeToUse), title(titleText), formTitle(titleText),
      question(questionTextValue), isForm(form) {
  setWantsKeyboardFocus(true);
  acceptButton.setButtonText(form ? "Save" : "Yes");
  cancelButton.setButtonText(form ? "Cancel" : "No");
  acceptButton.setColour(juce::TextButton::buttonColourId, theme.buttonAccept);
  acceptButton.onClick = [this] { accept(); };
  cancelButton.onClick = [this] { cancel(); };
  addAndMakeVisible(acceptButton);
  addAndMakeVisible(cancelButton);

  if (form) {
    styleField(nameField, {}, theme);
    styleField(notesField, "What it is for, or how to use it", theme);
    nameField.onTextChange = [this] { updateNameHint(); };
    nameField.onReturnKey = [this] { accept(); };
    notesField.onReturnKey = [this] { accept(); };
    nameField.onEscapeKey = [this] { cancel(); };
    notesField.onEscapeKey = [this] { cancel(); };
    folderButton.onClick = [this] {
      if (onPickFolder)
        onPickFolder(folderButton.getBounds());
    };
    addAndMakeVisible(nameField);
    addAndMakeVisible(notesField);
    addAndMakeVisible(folderButton);
  }
  computeLayout();
}

std::unique_ptr<PresetDialog>
PresetDialog::confirm(const topbar::Theme &theme, const juce::String &title,
                      const juce::String &question, std::function<void()> onYes,
                      bool focusNo) {
  std::unique_ptr<PresetDialog> dialog(new PresetDialog(theme, title, question, false));
  dialog->yesAction = std::move(onYes);
  dialog->focusNo = focusNo;
  return dialog;
}

std::unique_ptr<PresetDialog> PresetDialog::notice(const topbar::Theme &theme,
                                                   const juce::String &title,
                                                   const juce::String &message) {
  std::unique_ptr<PresetDialog> dialog(new PresetDialog(theme, title, message, false));
  dialog->isNotice = true;
  dialog->acceptButton.setButtonText("OK");
  dialog->cancelButton.setVisible(false);
  dialog->computeLayout();
  return dialog;
}

std::unique_ptr<PresetDialog> PresetDialog::action(const topbar::Theme &theme,
                                                   const juce::String &title,
                                                   const juce::String &message,
                                                   const juce::String &actionText,
                                                   std::function<void()> onAction) {
  auto dialog = confirm(theme, title, message, std::move(onAction));
  dialog->acceptButton.setButtonText(actionText);
  dialog->cancelButton.setButtonText("Close");
  dialog->computeLayout();
  return dialog;
}

std::unique_ptr<PresetDialog>
PresetDialog::newPreset(const topbar::Theme &theme, const juce::String &rootName,
                        const juce::String &initialName,
                        std::function<void(const NewPresetResult &)> onCreate) {
  std::unique_ptr<PresetDialog> dialog(new PresetDialog(theme, "Save preset", {}, true));
  dialog->rootName = rootName;
  dialog->createAction = std::move(onCreate);
  dialog->setFolder({}, {});
  dialog->nameField.setText(initialName, juce::dontSendNotification);
  dialog->updateNameHint();
  return dialog;
}

void PresetDialog::updateNameHint() {
  const auto name = nameField.getText().trim();
  if (name.isEmpty())
    nameHint = "Enter a name.";
  else if (name.containsAnyOf(forbiddenNameCharacters))
    nameHint = "A name cannot contain \\ / : * ? \" < > |";
  else
    nameHint = {};
  acceptButton.setEnabled(askingReplace || nameHint.isEmpty());
  repaint(rects.nameHint);
}

juce::String PresetDialog::folderDisplayName() const {
  return folderPath.isEmpty() || folderName.isEmpty() ? rootName : folderName;
}

void PresetDialog::setFolder(const juce::String &relativePath,
                             const juce::String &displayName) {
  folderPath = relativePath;
  folderName = displayName;
  folderButton.setButtonText(relativePath.isEmpty()
                                 ? rootName
                                 : rootName + " / " +
                                       relativePath.replace("/", " / "));
}

void PresetDialog::computeLayout() {
  int y = pad;
  const int titleTextHeight =
      std::max(titleHeight, wrappedHeight(titleText(title, theme)));
  rects.title = {pad, y, width - 2 * pad, titleTextHeight};
  y += titleTextHeight + gap;
  const int innerWidth = width - 2 * pad;
  if (isForm) {
    const auto place = [&](juce::Rectangle<int> &label,
                           juce::Rectangle<int> &field) {
      label = {pad, y, innerWidth, labelHeight};
      y += labelHeight;
      field = {pad, y, innerWidth, fieldHeight};
      y += fieldHeight + gap;
    };
    place(rects.nameLabel, rects.name);
    rects.nameHint = {pad, y - gap, innerWidth, labelHeight};
    y += labelHeight - gap;
    place(rects.notesLabel, rects.notes);
    place(rects.folderLabel, rects.folder);
  } else {
    const int height = wrappedHeight(questionText(question, theme));
    rects.question = {pad, y, innerWidth, height};
    y += height + gap;
  }
  y += gap;
  rects.cancel = {width - pad - buttonWidth, y, buttonWidth, buttonHeight};
  const int acceptWidth = std::max(
      buttonWidth, juce::GlyphArrangement::getStringWidthInt(
                       PresetLookAndFeel::font(topbar::Weight::regular, bodyFontSize),
                       acceptButton.getButtonText()) +
                       2 * buttonTextMargin);
  rects.accept = isNotice ? rects.cancel
                          : juce::Rectangle<int>(
                                rects.cancel.getX() - gap - acceptWidth, y,
                                acceptWidth, buttonHeight);
  setSize(width, y + buttonHeight + pad);
}

void PresetDialog::resized() {
  acceptButton.setBounds(rects.accept);
  cancelButton.setBounds(rects.cancel);
  if (isForm) {
    nameField.setBounds(rects.name);
    notesField.setBounds(rects.notes);
    folderButton.setBounds(rects.folder);
  }
}

void PresetDialog::paint(juce::Graphics &g) {
  PresetLookAndFeel::drawCard(g, getLocalBounds(), theme);
  titleText(title, theme).draw(g, rects.title.toFloat());
  if (!isForm) {
    questionText(question, theme).draw(g, rects.question.toFloat());
    return;
  }
  if (askingReplace) {
    questionText(replaceQuestion, theme)
        .draw(g, rects.nameLabel
                     .withBottom(rects.folder.getBottom())
                     .toFloat());
    return;
  }
  g.setColour(theme.dialogLabel);
  g.setFont(PresetLookAndFeel::font(topbar::Weight::regular, 12.0f));
  g.drawText("Name", rects.nameLabel, juce::Justification::centredLeft);
  g.drawText("Notes (optional)", rects.notesLabel,
             juce::Justification::centredLeft);
  g.drawText("Folder", rects.folderLabel, juce::Justification::centredLeft);
  g.drawText(nameHint, rects.nameHint, juce::Justification::centredLeft, true);
}

void PresetDialog::focusFirstField() {
  if (askingReplace || focusNo)
    cancelButton.grabKeyboardFocus();
  else if (isForm)
    nameField.grabKeyboardFocus();
  else
    grabKeyboardFocus();
}

bool PresetDialog::keyPressed(const juce::KeyPress &key) {
  if (key == juce::KeyPress::returnKey) {
    accept();
    return true;
  }
  if (key == juce::KeyPress::escapeKey) {
    cancel();
    return true;
  }
  return false;
}

void PresetDialog::accept() {
  if (!isForm) {
    if (yesAction)
      yesAction();
  } else if (askingReplace) {
    finishSave();
    return;
  } else {
    const auto name = nameField.getText().trim();
    if (!acceptButton.isEnabled())
      return;
    if (nameExists && nameExists(name, folderPath)) {
      showReplaceQuestion(name);
      return;
    }
    finishSave();
    return;
  }
  if (onFinished)
    onFinished(true);
}

void PresetDialog::finishSave() {
  if (createAction)
    createAction({nameField.getText().trim(), notesField.getText().trim(),
                  folderPath});
  if (onFinished)
    onFinished(true);
}

void PresetDialog::showReplaceQuestion(const juce::String &name) {
  askingReplace = true;
  title = "Replace " + quoted(name) + "?";
  replaceQuestion = "A preset with this name already exists in " +
                    quoted(folderDisplayName()) +
                    ". Replacing it cannot be undone.";
  acceptButton.setButtonText("Yes");
  cancelButton.setButtonText("No");
  acceptButton.setEnabled(true);
  for (juce::Component *field : {static_cast<juce::Component *>(&nameField),
                                 static_cast<juce::Component *>(&notesField),
                                 static_cast<juce::Component *>(&folderButton)})
    field->setVisible(false);
  computeLayout();
  resized();
  cancelButton.grabKeyboardFocus();
  repaint();
}

void PresetDialog::showFields() {
  askingReplace = false;
  title = formTitle;
  computeLayout();
  resized();
  acceptButton.setButtonText("Save");
  cancelButton.setButtonText("Cancel");
  for (juce::Component *field : {static_cast<juce::Component *>(&nameField),
                                 static_cast<juce::Component *>(&notesField),
                                 static_cast<juce::Component *>(&folderButton)})
    field->setVisible(true);
  updateNameHint();
  nameField.grabKeyboardFocus();
  repaint();
}

void PresetDialog::cancel() {
  if (askingReplace) {
    showFields();
    return;
  }
  if (onEscape)
    onEscape();
  else if (onFinished)
    onFinished(false);
}

} // namespace analog::presets
