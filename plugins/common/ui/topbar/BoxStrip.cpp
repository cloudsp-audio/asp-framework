#include "BoxStrip.h"

namespace analog::topbar {

BoxStrip::BoxStrip(const Theme &themeToUse) : theme(themeToUse) {
  setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void BoxStrip::setCells(std::vector<Cell> newCells) {
  cells = std::move(newCells);
  if (cells.empty())
    return;
  float first = cells.front().left, last = cells.front().right;
  for (const auto &cell : cells) {
    first = std::min(first, cell.left);
    last = std::max(last, cell.right);
  }
  const int pad = 2;
  const int x = static_cast<int>(std::floor(first)) - pad;
  const int right = static_cast<int>(std::ceil(last)) + pad;
  setBounds(x, 0, right - x, metrics::barHeight);
  repaint();
}

void BoxStrip::setCellActive(int index, bool active) {
  if (index < 0 || index >= cellCount() || cells[index].active == active)
    return;
  cells[index].active = active;
  repaintCell(index);
}

void BoxStrip::repaintCell(int index) {
  if (index >= 0 && index < cellCount())
    repaint(cellArea(cells[index])
                .expanded(metrics::borderWidth)
                .getSmallestIntegerContainer());
}

juce::Rectangle<float> BoxStrip::cellArea(const Cell &cell) const {
  return {cell.left - static_cast<float>(getX()), metrics::boxTop,
          cell.right - cell.left, metrics::boxHeight};
}

juce::Rectangle<float> BoxStrip::cellAreaInParent(int index) const {
  return cellArea(cells[index]).translated(static_cast<float>(getX()), 0.0f);
}

int BoxStrip::cellAt(juce::Point<int> position) const {
  const auto point = position.toFloat();
  for (int i = 0; i < cellCount(); ++i)
    if (cellArea(cells[i]).contains(point))
      return i;
  return -1;
}

bool BoxStrip::hitTest(int x, int y) { return cellAt({x, y}) >= 0; }

void BoxStrip::setHover(int index) {
  if (index == hover)
    return;
  const int previous = hover;
  hover = index;
  repaintCell(previous);
  repaintCell(hover);
}

void BoxStrip::mouseMove(const juce::MouseEvent &event) {
  setHover(cellAt(event.getPosition()));
}

void BoxStrip::mouseDown(const juce::MouseEvent &event) {
  pressed = cellAt(event.getPosition());
}

void BoxStrip::mouseUp(const juce::MouseEvent &event) {
  const int index = cellAt(event.getPosition());
  const int started = pressed;
  pressed = -1;
  if (index < 0 || index != started || event.mouseWasDraggedSinceMouseDown())
    return;
  if (cells[index].onClick)
    cells[index].onClick();
}

juce::Colour BoxStrip::inkFor(const Cell &cell, bool isHovered) const {
  return theme.pick(cell.active ? theme.boxCellTextActive : theme.boxCellText, isHovered);
}

void BoxStrip::paintFill(juce::Graphics &g, const Cell &cell, bool isHovered) const {
  g.setColour(theme.pick(cell.active ? theme.boxCellFillActive : theme.boxCellFill, isHovered));
  g.fillRect(cellArea(cell));
}

void BoxStrip::paintOutline(juce::Graphics &g, const Cell &cell,
                            bool isHovered) const {
  g.setColour(theme.pick(theme.boxCellOutline, isHovered));
  g.drawRect(cellArea(cell).expanded(metrics::borderWidth / 2.0f),
             metrics::borderWidth);
}

void BoxStrip::paint(juce::Graphics &g) {
  const auto clip = g.getClipBounds().toFloat();
  const auto visible = [&](const Cell &cell) {
    return cellArea(cell).expanded(metrics::borderWidth).intersects(clip);
  };
  for (int i = 0; i < cellCount(); ++i)
    if (visible(cells[i]))
      paintFill(g, cells[i], i == hover);
  for (int i = 0; i < cellCount(); ++i)
    if (i != hover && visible(cells[i]))
      paintOutline(g, cells[i], false);
  if (hover >= 0 && visible(cells[hover]))
    paintOutline(g, cells[hover], true);
  for (int i = 0; i < cellCount(); ++i)
    if (visible(cells[i]) && cells[i].drawContent)
      cells[i].drawContent(g, cellArea(cells[i]), inkFor(cells[i], i == hover));
}

} // namespace analog::topbar
