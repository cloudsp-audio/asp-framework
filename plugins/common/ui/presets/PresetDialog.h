#pragma once

#include "PresetLookAndFeel.h"

#include <functional>

namespace analog::presets {

// A small card drawn inside the editor: a Yes/No question, a notice with OK,
// or the Save preset form (name, notes, folder). If the name is taken, the form
// swaps its fields for a Replace question and No goes back to the fields with
// the inputs kept. Never a window of its own.
class PresetDialog : public juce::Component {
public:
  struct NewPresetResult {
    juce::String name;
    juce::String notes;
    juce::String folderPath;
  };

  static constexpr int width = 320;

  // focusNo starts the keyboard focus on "No" (used where Yes cannot be undone).
  static std::unique_ptr<PresetDialog>
  confirm(const topbar::Theme &theme, const juce::String &title, const juce::String &question,
          std::function<void()> onYes, bool focusNo = false);

  // A message with a single OK button.
  static std::unique_ptr<PresetDialog> notice(const topbar::Theme &theme,
                                              const juce::String &title,
                                              const juce::String &message);

  // A message with an action button and Close.
  static std::unique_ptr<PresetDialog> action(const topbar::Theme &theme,
                                              const juce::String &title,
                                              const juce::String &message,
                                              const juce::String &actionText,
                                              std::function<void()> onAction);

  // The name field starts with initialName.
  static std::unique_ptr<PresetDialog>
  newPreset(const topbar::Theme &theme, const juce::String &rootName,
            const juce::String &initialName,
            std::function<void(const NewPresetResult &)> onCreate);

  // Set by the overlay; accepted is true after the action ran.
  std::function<void(bool accepted)> onFinished;
  std::function<void()> onEscape;
  // True if a preset of that name already exists in that folder.
  std::function<bool(const juce::String &name, const juce::String &folder)>
      nameExists;
  // Asks the overlay to open the folder selector under this rectangle (in this
  // dialog's parent coordinates).
  std::function<void(juce::Rectangle<int> anchor)> onPickFolder;

  void setFolder(const juce::String &relativePath,
                 const juce::String &displayName);
  const juce::String &getFolderPath() const { return folderPath; }

  void paint(juce::Graphics &g) override;
  void resized() override;
  bool keyPressed(const juce::KeyPress &key) override;
  void focusFirstField();

private:
  PresetDialog(const topbar::Theme &theme, const juce::String &title,
               const juce::String &question, bool form);

  void accept();
  void cancel();
  void showReplaceQuestion(const juce::String &name);
  void showFields();
  void finishSave();
  void computeLayout();
  void updateNameHint();
  juce::String folderDisplayName() const;

  const topbar::Theme theme;
  juce::String title;
  const juce::String formTitle;
  juce::String question;
  bool isForm;
  bool isNotice = false;
  bool focusNo = false;
  bool askingReplace = false;
  juce::String replaceQuestion;
  juce::String nameHint;
  struct Rects {
    juce::Rectangle<int> title, question, nameLabel, name, nameHint, notesLabel,
        notes, folderLabel, folder, accept, cancel;
  } rects;
  juce::String folderPath;
  juce::String folderName;
  juce::String rootName;
  std::function<void()> yesAction;
  std::function<void(const NewPresetResult &)> createAction;
  juce::TextEditor nameField;
  juce::TextEditor notesField;
  juce::TextButton folderButton;
  juce::TextButton acceptButton;
  juce::TextButton cancelButton;
};

} // namespace analog::presets
