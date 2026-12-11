#include "TopBarMenuLayer.h"

namespace analog::topbar {

namespace {

constexpr int menuEdgeMargin = 4;

} // namespace

TopBarMenuLayer::TopBarMenuLayer(juce::Component &host, const Theme &themeToUse,
                                 juce::Rectangle<int> hardware,
                                 std::function<void()> closedCallback)
    : theme(themeToUse), hardwareArea(hardware),
      onClosed(std::move(closedCallback)) {
  setWantsKeyboardFocus(true);
  setBounds(host.getLocalBounds());
  host.addAndMakeVisible(*this);
  toFront(false);
}

void TopBarMenuLayer::show(std::unique_ptr<TopBarMenu> newMenu,
                           int anchorRight) {
  menu = std::move(newMenu);
  addAndMakeVisible(*menu);
  menu->openSubmenu = [this](const MenuItem &opener, juce::Rectangle<int> area) {
    showSubmenu(opener, area);
  };
  menu->closeSubmenu = [this] { hideSubmenu(); };
  const int x = juce::jlimit(menuEdgeMargin,
                             std::max(menuEdgeMargin,
                                      getWidth() - menu->getWidth() - menuEdgeMargin),
                             anchorRight - menu->getWidth());
  menu->setTopLeftPosition(x, hardwareArea.getY());
  grabKeyboardFocus();
}

void TopBarMenuLayer::showSubmenu(const MenuItem &opener,
                                  juce::Rectangle<int> openerArea) {
  MenuSection section;
  section.items = opener.children;
  section.ticks = true;
  std::vector<MenuSection> sections;
  sections.push_back(std::move(section));
  submenu = std::make_unique<TopBarMenu>(theme, std::move(sections),
                                         [this] { close(); });
  addAndMakeVisible(*submenu);
  const int rightX = menu->getRight();
  const int x = rightX + submenu->getWidth() + menuEdgeMargin <= getWidth()
                    ? rightX
                    : menu->getX() - submenu->getWidth();
  const int maxY = std::max(hardwareArea.getY(),
                            getHeight() - submenu->getHeight() - menuEdgeMargin);
  const int y = std::min(menu->getY() + openerArea.getY(), maxY);
  submenu->setTopLeftPosition(std::max(menuEdgeMargin, x), y);
}

void TopBarMenuLayer::hideSubmenu() { submenu.reset(); }

void TopBarMenuLayer::close() {
  if (closing)
    return;
  closing = true;
  setVisible(false);
  if (onClosed)
    onClosed();
}

void TopBarMenuLayer::paint(juce::Graphics &g) {
  g.setColour(theme.menuDim);
  g.fillRect(hardwareArea);
}

void TopBarMenuLayer::mouseDown(const juce::MouseEvent &) { close(); }

bool TopBarMenuLayer::keyPressed(const juce::KeyPress &key) {
  if (key == juce::KeyPress::escapeKey)
    close();
  return true;
}

} // namespace analog::topbar
