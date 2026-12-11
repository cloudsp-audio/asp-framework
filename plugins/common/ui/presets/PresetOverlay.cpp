#include "PresetOverlay.h"

namespace analog::presets {

PresetOverlay::PresetOverlay(juce::Component &host,
                             PresetLookAndFeel &lookAndFeel,
                             juce::Rectangle<int> hardware,
                             std::function<void()> closedCallback)
    : theme(lookAndFeel.theme), hardwareArea(hardware), onClosed(std::move(closedCallback)) {
  setLookAndFeel(&lookAndFeel);
  setWantsKeyboardFocus(true);
  setBounds(host.getLocalBounds());
  host.addAndMakeVisible(*this);
  toFront(false);
}

void PresetOverlay::showMenu(std::unique_ptr<PresetMenu> newMenu) {
  menu = std::move(newMenu);
  addAndMakeVisible(*menu);
  grabKeyboardFocus();
}

void PresetOverlay::showDialog(std::unique_ptr<PresetDialog> newDialog) {
  dialog = std::move(newDialog);
  if (menu != nullptr)
    menu->setVisible(false);
  dialog->onEscape = [this] { handleEscape(); };
  dialog->onFinished = [this](bool accepted) { dismissDialog(accepted); };
  addAndMakeVisible(*dialog);
  dialog->setTopLeftPosition((getWidth() - dialog->getWidth()) / 2,
                             std::max(4, (getHeight() - dialog->getHeight()) / 2));
  repaint();
  dialog->focusFirstField();
}

void PresetOverlay::showFolderMenu(std::unique_ptr<PresetMenu> newMenu) {
  folderMenu = std::move(newMenu);
  addAndMakeVisible(*folderMenu);
}

void PresetOverlay::closeFolderMenu() {
  if (folderMenu == nullptr)
    return;
  // Deleted later: this is usually called from inside the menu's own mouse
  // event. Detached first so the overlay cannot delete it a second time.
  auto *doomed = folderMenu.release();
  removeChildComponent(doomed);
  juce::MessageManager::callAsync([doomed] { delete doomed; });
  if (dialog != nullptr)
    dialog->focusFirstField();
}

void PresetOverlay::dismissDialog(bool closeEverything) {
  if (closeEverything) {
    closeAll();
    return;
  }
  if (dialog == nullptr)
    return;
  auto *doomed = dialog.release();
  removeChildComponent(doomed);
  juce::MessageManager::callAsync([doomed] { delete doomed; });
  if (folderMenu != nullptr)
    closeFolderMenu();
  if (menu != nullptr) {
    menu->setVisible(true);
    grabKeyboardFocus();
  } else {
    closeAll();
  }
  repaint();
}

void PresetOverlay::closeAll() {
  if (closing)
    return;
  closing = true;
  setVisible(false);
  if (onClosed)
    onClosed();
}

void PresetOverlay::handleEscape() {
  if (folderMenu != nullptr)
    closeFolderMenu();
  else if (dialog != nullptr)
    dismissDialog(false);
  else
    closeAll();
}

void PresetOverlay::paint(juce::Graphics &g) {
  if (dialog != nullptr) {
    g.fillAll(theme.dialogScrim);
    return;
  }
  g.setColour(theme.presetDim);
  g.fillRect(hardwareArea);
}

void PresetOverlay::mouseDown(const juce::MouseEvent &) {
  if (folderMenu != nullptr)
    closeFolderMenu();
  else
    closeAll();
}

bool PresetOverlay::keyPressed(const juce::KeyPress &key) {
  if (key == juce::KeyPress::escapeKey) {
    handleEscape();
    return true;
  }
  return true;
}

} // namespace analog::presets
