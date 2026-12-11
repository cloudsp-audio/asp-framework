#pragma once

#include "TopBarMenu.h"

#include <functional>
#include <memory>

namespace analog::topbar {

// Covers the whole editor while a bar menu is open: darkens the hardware area
// (plain black layer, no blur), draws the menu on top, and closes on a click
// outside the menu or Esc. The owner deletes it after onClosed.
class TopBarMenuLayer : public juce::Component {
public:
  TopBarMenuLayer(juce::Component &host, const Theme &theme,
                  juce::Rectangle<int> hardwareArea,
                  std::function<void()> onClosed);

  // The menu opens under the bar with its right edge on anchorRight, kept
  // inside the editor.
  void show(std::unique_ptr<TopBarMenu> newMenu, int anchorRight);
  void close();
  TopBarMenu *getMenu() const { return menu.get(); }

  void paint(juce::Graphics &g) override;
  void mouseDown(const juce::MouseEvent &event) override;
  bool keyPressed(const juce::KeyPress &key) override;

private:
  void showSubmenu(const MenuItem &opener, juce::Rectangle<int> openerArea);
  void hideSubmenu();

  const Theme &theme;
  juce::Rectangle<int> hardwareArea;
  std::unique_ptr<TopBarMenu> menu;
  std::unique_ptr<TopBarMenu> submenu;
  std::function<void()> onClosed;
  bool closing = false;
};

} // namespace analog::topbar
