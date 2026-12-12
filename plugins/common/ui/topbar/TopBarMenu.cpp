#include "TopBarMenu.h"

#include "TopBarGlyphs.h"
#include "ui/presets/PresetLookAndFeel.h"

#include <algorithm>

namespace analog::topbar {

namespace {

constexpr int padding = 8;
constexpr int titleHeight = 24;
constexpr int rowHeight = 24;
constexpr int cellWidth = 48;
constexpr int rowTextPadding = 12;
constexpr int minimumWidth = 150;
constexpr int footerLineHeight = 16;
constexpr int noteHeight = 16;
constexpr int hintHeight = 14;
constexpr int sectionGap = 8;
constexpr float footerFontScale = 0.8f;
constexpr float rowBaselineBelowCentre = 5.25f;

} // namespace

bool TopBarMenu::hasHints(const MenuSection &section) {
  return std::any_of(section.items.begin(), section.items.end(),
                     [](const MenuItem &item) { return item.hint.isNotEmpty(); });
}

juce::Font TopBarMenu::smallFont() const {
  return fonts->font(Weight::regular, metrics::fontSize * footerFontScale);
}

TopBarMenu::TopBarMenu(const Theme &themeToUse,
                       std::vector<MenuSection> menuSections,
                       std::function<void()> close)
    : theme(themeToUse), sections(std::move(menuSections)),
      requestClose(std::move(close)) {
  layOut();
  signature = stateSignature();
}

void TopBarMenu::setFooter(std::function<juce::String()> provider) {
  footerProvider = std::move(provider);
  footer = footerProvider();
  layOut();
}

int TopBarMenu::lineCount(const juce::String &text) {
  return text.isEmpty() ? 0 : text.retainCharacters("\n").length() + 1;
}

int TopBarMenu::widestRow() const {
  int width = minimumWidth;
  const auto smallWidth = [this](const juce::String &text) {
    return juce::GlyphArrangement::getStringWidth(smallFont(), text);
  };
  for (const auto &section : sections) {
    const float heading =
        std::max(fonts->textWidth(Weight::bold, metrics::fontSize, section.title),
                 smallWidth(section.note));
    width = std::max(width, 2 * padding + 2 * rowTextPadding +
                                static_cast<int>(std::ceil(heading)));
    if (section.horizontal) {
      int cell = cellWidth;
      for (const auto &item : section.items) {
        const float text = std::max(
            fonts->textWidth(Weight::regular, metrics::fontSize, item.text),
            smallWidth(item.hint));
        cell = std::max(cell, rowTextPadding + static_cast<int>(std::ceil(text)));
      }
      width = std::max(width, 2 * padding +
                                  cell * static_cast<int>(section.items.size()));
      continue;
    }
    for (const auto &item : section.items) {
      const float text =
          fonts->textWidth(Weight::regular, metrics::fontSize, item.text);
      const int extra = (section.ticks ? presets::PresetLookAndFeel::tickWidth : 0) +
                        (item.submenu.empty()
                             ? 0
                             : presets::PresetLookAndFeel::arrowWidth);
      width = std::max(width, 2 * padding + 2 * rowTextPadding + extra +
                                  static_cast<int>(std::ceil(text)));
    }
  }
  return width;
}

void TopBarMenu::layOut() {
  slots.clear();
  titles.clear();
  notes.clear();
  rules.clear();
  const int width = widestRow();
  const int inner = width - 2 * padding;
  int y = padding;
  for (size_t index = 0; index < sections.size(); ++index) {
    const auto &section = sections[index];
    if (section.title.isNotEmpty()) {
      titles.push_back({{padding, y, inner, titleHeight}, section.title});
      y += titleHeight;
      if (section.note.isNotEmpty()) {
        notes.push_back({{padding, y, inner, noteHeight}, section.note});
        y += noteHeight;
      }
      if (!section.items.empty())
        rules.push_back(static_cast<float>(y));
    }
    if (section.horizontal && !section.items.empty()) {
      const int each = inner / static_cast<int>(section.items.size());
      const int height = rowHeight + (hasHints(section) ? hintHeight : 0);
      int x = padding;
      for (const auto &item : section.items) {
        slots.push_back({{x, y, each, height}, &item, true, false});
        x += each;
      }
      y += height;
    } else {
      for (const auto &item : section.items) {
        slots.push_back(
            {{padding, y, inner, rowHeight}, &item, false, section.ticks});
        y += rowHeight;
      }
    }
    const bool hasNext = index + 1 < sections.size();
    if (hasNext && sections[index + 1].continuesAbove)
      continue;
    if (hasNext)
      rules.push_back(static_cast<float>(y) + sectionGap / 2.0f);
    if (hasNext || footer.isNotEmpty())
      y += sectionGap;
  }
  footerArea = {};
  if (footer.isNotEmpty()) {
    footerArea = {padding + rowTextPadding, y + padding, inner - rowTextPadding,
                  lineCount(footer) * footerLineHeight};
    y = footerArea.getBottom();
  }
  setSize(width, y + padding);
}

juce::String TopBarMenu::stateSignature() const {
  juce::String bits;
  for (const auto &slot : slots)
    bits += (slot.item->isSelected && slot.item->isSelected()) ? "1" : "0";
  return bits;
}

void TopBarMenu::refresh() {
  const auto newFooter = footerProvider ? footerProvider() : juce::String();
  const auto newSignature = stateSignature();
  if (newFooter == footer && newSignature == signature)
    return;
  const bool resize = lineCount(newFooter) != lineCount(footer);
  footer = newFooter;
  signature = newSignature;
  if (resize)
    layOut();
  repaint();
}

int TopBarMenu::slotAt(juce::Point<int> position) const {
  for (int i = 0; i < static_cast<int>(slots.size()); ++i)
    if (slots[i].area.contains(position))
      return i;
  return -1;
}

void TopBarMenu::setHover(int index) {
  if (index == hover)
    return;
  const int previous = hover;
  hover = index;
  for (const int i : {previous, hover})
    if (i >= 0)
      repaint(slots[i].area);
  if (hover >= 0)
    showSubmenuFor(hover);
}

void TopBarMenu::showSubmenuFor(int index) {
  const auto &item = *slots[index].item;
  if (!item.submenu.empty()) {
    if (opened == index)
      return;
    opened = index;
    if (openSubmenu)
      openSubmenu(item, slots[index].area);
    repaint(slots[index].area);
  } else if (opened >= 0) {
    repaint(slots[opened].area);
    opened = -1;
    if (closeSubmenu)
      closeSubmenu();
  }
}

void TopBarMenu::mouseMove(const juce::MouseEvent &event) {
  setHover(slotAt(event.getPosition()));
}

void TopBarMenu::mouseUp(const juce::MouseEvent &event) {
  const int index = slotAt(event.getPosition());
  if (index < 0 || event.mouseWasDraggedSinceMouseDown())
    return;
  const auto &item = *slots[index].item;
  if (item.onChoose)
    item.onChoose();
  if (item.closesMenu && requestClose)
    requestClose();
  else
    refresh();
}

void TopBarMenu::paintSlot(juce::Graphics &g, const Slot &slot,
                           bool isHovered) const {
  if (isHovered) {
    g.setColour(theme.menuRowHover());
    g.fillRect(slot.area);
  }
  const bool selected = slot.item->isSelected && slot.item->isSelected();
  const auto ink = theme.pick(selected ? theme.menuTextSelected : theme.menuText, isHovered);
  const bool hinted = slot.item->hint.isNotEmpty();
  const float baseline = static_cast<float>(slot.area.getCentreY()) +
                         rowBaselineBelowCentre -
                         (hinted ? hintHeight / 2.0f : 0.0f);
  int textX = slot.area.getX() + rowTextPadding;
  if (slot.ticks) {
    g.setColour(ink);
    if (selected)
      presets::PresetLookAndFeel::drawTick(
          g, {textX, slot.area.getY(), presets::PresetLookAndFeel::tickWidth,
              slot.area.getHeight()});
    textX += presets::PresetLookAndFeel::tickWidth;
  }
  if (!slot.item->submenu.empty()) {
    g.setColour(ink);
    presets::PresetLookAndFeel::drawArrow(
        g, slot.area.withTrimmedLeft(slot.area.getWidth() - rowTextPadding -
                                     presets::PresetLookAndFeel::arrowWidth)
               .withWidth(presets::PresetLookAndFeel::arrowWidth));
  }
  const float anchor = slot.centred ? static_cast<float>(slot.area.getCentreX())
                                    : static_cast<float>(textX);
  drawTextOnBaseline(g, fonts->font(Weight::regular, metrics::fontSize),
                     slot.item->text, anchor, baseline, slot.centred, ink);
  if (hinted)
    drawTextOnBaseline(g, smallFont(), slot.item->hint, anchor,
                       baseline + hintHeight, slot.centred,
                       theme.pick(theme.menuFooterText, isHovered));
}

void TopBarMenu::paint(juce::Graphics &g) {
  g.fillAll(theme.menuBackground);
  g.setColour(theme.menuBorder);
  g.drawRect(getLocalBounds().toFloat(), metrics::borderWidth);
  const auto titleFont = fonts->font(Weight::bold, metrics::fontSize);
  for (const auto &[area, title] : titles)
    drawTextOnBaseline(g, titleFont, title,
                       static_cast<float>(area.getX() + rowTextPadding),
                       static_cast<float>(area.getCentreY()) + rowBaselineBelowCentre,
                       false, theme.menuTitleText);
  for (const auto &[area, note] : notes)
    drawTextOnBaseline(g, smallFont(), note,
                       static_cast<float>(area.getX() + rowTextPadding),
                       static_cast<float>(area.getCentreY()) + rowBaselineBelowCentre,
                       false, theme.menuFooterText);
  for (int i = 0; i < static_cast<int>(slots.size()); ++i)
    paintSlot(g, slots[i], i == hover || i == opened);
  g.setColour(theme.menuRule);
  for (const float y : rules)
    g.fillRect(static_cast<float>(padding), y - metrics::borderWidth / 2.0f,
               static_cast<float>(getWidth() - 2 * padding), metrics::borderWidth);
  if (footer.isEmpty())
    return;
  g.setColour(theme.menuRule);
  g.fillRect(static_cast<float>(padding),
             static_cast<float>(footerArea.getY() - padding / 2),
             static_cast<float>(getWidth() - 2 * padding), metrics::borderWidth);
  g.setColour(theme.menuFooterText);
  g.setFont(smallFont());
  g.drawFittedText(footer, footerArea, juce::Justification::topLeft,
                   lineCount(footer));
}

} // namespace analog::topbar
