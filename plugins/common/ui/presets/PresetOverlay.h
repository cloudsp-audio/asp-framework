#pragma once

#include "PresetDialog.h"
#include "PresetMenu.h"

#include <functional>
#include <memory>

namespace analog::presets {

// Full-editor layer holding at most one menu, one dialog on top of it, and one
// folder selector on top of the dialog. Esc closes the top layer; a click outside closes the
// folder selector if open, otherwise the whole overlay. The owner deletes the overlay after onClosed; nothing is kept while
// closed.
class PresetOverlay : public juce::Component {
public:
  // hardwareArea is darkened while a menu is open (the whole host while a
  // dialog is open).
  PresetOverlay(juce::Component &host, PresetLookAndFeel &lookAndFeel,
                juce::Rectangle<int> hardwareArea,
                std::function<void()> onClosed);

  juce::Rectangle<int> areaInHost() const { return getLocalBounds(); }

  void showMenu(std::unique_ptr<PresetMenu> newMenu);
  void showDialog(std::unique_ptr<PresetDialog> newDialog);
  void showFolderMenu(std::unique_ptr<PresetMenu> newMenu);
  PresetDialog *getDialog() const { return dialog.get(); }
  PresetMenu *getMenu() const { return menu.get(); }
  PresetMenu *getFolderMenu() const { return folderMenu.get(); }
  void closeFolderMenu();
  void closeAll();

  void handleEscape();

  void paint(juce::Graphics &g) override;
  void mouseDown(const juce::MouseEvent &event) override;
  bool keyPressed(const juce::KeyPress &key) override;

private:
  void dismissDialog(bool closeEverything);

  std::unique_ptr<PresetMenu> menu;
  std::unique_ptr<PresetDialog> dialog;
  std::unique_ptr<PresetMenu> folderMenu;
  const topbar::Theme &theme;
  juce::Rectangle<int> hardwareArea;
  std::function<void()> onClosed;
  bool closing = false;
};

} // namespace analog::presets
