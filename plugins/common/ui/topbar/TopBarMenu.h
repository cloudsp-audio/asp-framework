#pragma once

#include "TopBarFonts.h"
#include "TopBarTheme.h"

#include <functional>
#include <vector>

namespace analog::topbar {

struct MenuSection;

struct MenuItem {
  juce::String text;
  std::function<bool()> isSelected;
  std::function<void()> onChoose;
  bool closesMenu = false;
  // Non-empty: the row shows an arrow and opens these as a submenu on hover.
  std::vector<MenuSection> submenu;
  // Optional second, smaller line under the text.
  juce::String hint;
};

struct MenuSection {
  juce::String title;
  std::vector<MenuItem> items;
  bool horizontal = false;
  // Reserves a column in front of the text and draws the preset browser's
  // checkmark on selected rows.
  bool ticks = false;
  // Optional smaller line under the title.
  juce::String note;
  // No separator or gap above: drawn as another row of the section before.
  bool continuesAbove = false;
};

// Plain child component (never a PopupMenu or OS window): sections of rows or
// side-by-side cells, each optionally under a bold, inert heading, split by
// separator lines, selected items in the active colour, and an
// optional read-only footer.
class TopBarMenu : public juce::Component {
public:
  TopBarMenu(const Theme &theme, std::vector<MenuSection> sections,
             std::function<void()> requestClose);

  void setFooter(std::function<juce::String()> provider);
  // Repaints only if a selection or the footer changed; called at 4 Hz while
  // the menu is open.
  void refresh();

  void paint(juce::Graphics &g) override;
  void mouseMove(const juce::MouseEvent &event) override;
  void mouseExit(const juce::MouseEvent &) override { setHover(-1); }
  void mouseUp(const juce::MouseEvent &event) override;

  // Set by the layer: open the children of a row (given its area in this
  // menu's coordinates), or close any open submenu.
  std::function<void(const MenuItem &, juce::Rectangle<int>)> openSubmenu;
  std::function<void()> closeSubmenu;

private:
  struct Slot {
    juce::Rectangle<int> area;
    const MenuItem *item;
    bool centred;
    bool ticks;
  };

  void showSubmenuFor(int index);

  void layOut();
  int widestRow() const;
  int slotAt(juce::Point<int> position) const;
  void setHover(int index);
  juce::String stateSignature() const;
  void paintSlot(juce::Graphics &g, const Slot &slot, bool hover) const;
  static int lineCount(const juce::String &text);
  static bool hasHints(const MenuSection &section);
  juce::Font smallFont() const;

  const Theme &theme;
  juce::SharedResourcePointer<TopBarFonts> fonts;
  std::vector<MenuSection> sections;
  std::function<void()> requestClose;
  std::function<juce::String()> footerProvider;
  std::vector<Slot> slots;
  std::vector<std::pair<juce::Rectangle<int>, juce::String>> titles;
  std::vector<std::pair<juce::Rectangle<int>, juce::String>> notes;
  std::vector<float> rules;
  juce::Rectangle<int> footerArea;
  juce::String footer;
  juce::String signature;
  int hover = -1;
  int opened = -1;
};

} // namespace analog::topbar
