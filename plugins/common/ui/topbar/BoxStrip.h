#pragma once

#include "TopBarTheme.h"

#include <functional>
#include <vector>

namespace analog::topbar {

// A row of boxes whose neighbours share one border line. Draws fills, then all
// outlines (the hovered box last so its brighter edge wins), then contents.
class BoxStrip : public juce::Component {
public:
  struct Cell {
    // Border centre lines, in the parent's coordinates.
    float left = 0.0f;
    float right = 0.0f;
    bool active = false;
    // area is the box centre-line rectangle in this component's coordinates.
    std::function<void(juce::Graphics &g, juce::Rectangle<float> area,
                       juce::Colour ink)>
        drawContent;
    std::function<void()> onClick;
  };

  explicit BoxStrip(const Theme &theme);

  void setCells(std::vector<Cell> newCells);
  void setCellActive(int index, bool active);
  void repaintCell(int index);
  int cellCount() const { return static_cast<int>(cells.size()); }
  juce::Rectangle<float> cellAreaInParent(int index) const;

  void paint(juce::Graphics &g) override;
  bool hitTest(int x, int y) override;
  void mouseMove(const juce::MouseEvent &event) override;
  void mouseDown(const juce::MouseEvent &event) override;
  void mouseExit(const juce::MouseEvent &) override { setHover(-1); }
  void mouseUp(const juce::MouseEvent &event) override;

protected:
  const Theme &theme;

private:
  juce::Rectangle<float> cellArea(const Cell &cell) const;
  int cellAt(juce::Point<int> position) const;
  void setHover(int index);
  juce::Colour inkFor(const Cell &cell, bool hover) const;
  void paintFill(juce::Graphics &g, const Cell &cell, bool hover) const;
  void paintOutline(juce::Graphics &g, const Cell &cell, bool hover) const;

  std::vector<Cell> cells;
  int hover = -1;
  int pressed = -1;
};

} // namespace analog::topbar
