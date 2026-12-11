#pragma once

#include "PresetLookAndFeel.h"
#include "presets/PresetManager.h"

#include <functional>
#include <vector>

namespace analog::presets {

// Miller-column menu drawn as one plain child component of the editor. No
// popup windows, no timers: columns open on hover and are rebuilt from a copy
// of the preset tree, so nothing outlives the menu.
class PresetMenu : public juce::Component {
public:
  enum class Mode { presets, folders };
  enum class Action { save, deletePreset, initialize };

  struct Options {
    topbar::Theme theme;
    Mode mode = Mode::presets;
    PresetNode tree;
    juce::String selectedPath;
    bool hasCurrent = false;
    juce::String currentPath;
    // Set when the user-chosen preset folder is gone; the browser then says so
    // instead of showing an empty list.
    bool userFolderMissing = false;
    juce::String userFolderPath;
    // Where the menu may draw, and the control it opens from, in the parent's
    // coordinates.
    juce::Rectangle<int> area;
    juce::Rectangle<int> anchor;
    std::function<juce::String(const PresetNode &)> notesFor;
    std::function<void(const PresetNode &)> presetChosen;
    std::function<void(const PresetNode &)> folderChosen;
    std::function<void(Action)> actionChosen;
  };

  static constexpr int maxVisibleColumns = 3;

  explicit PresetMenu(Options options);

  void paint(juce::Graphics &g) override;
  bool hitTest(int x, int y) override;
  void mouseMove(const juce::MouseEvent &event) override;
  void mouseDrag(const juce::MouseEvent &event) override;
  void mouseExit(const juce::MouseEvent &) override;
  void mouseUp(const juce::MouseEvent &event) override;
  void mouseWheelMove(const juce::MouseEvent &event,
                      const juce::MouseWheelDetails &wheel) override;

  int columnCount() const { return static_cast<int>(columns.size()); }
  // Opens the column for the given folder path (test and snapshot helper).
  void openPath(const juce::StringArray &folderNames);
  // Opens the columns along the current preset (or selected folder) and
  // scrolls each so the ticked row is visible.
  void openSelectedPath();
  void hoverPreset(const juce::String &name);

private:
  struct Row {
    juce::String text;
    const PresetNode *node = nullptr;
    bool hasAction = false;
    Action action = Action::save;
    bool arrow = false;
    bool ticked = false;
    bool enabled = true;
    bool separator = false;
  };

  struct Column {
    const PresetNode *source = nullptr;
    std::vector<Row> rows;
    std::vector<Row> footer;
    // Non-clickable centred text drawn below the rows when there is nothing
    // to list (empty folder, or missing preset folder).
    juce::AttributedString message;
    int messageHeight = 0;
    int width = 0;
    int height = 0;
    int scroll = 0;
    int top = 0;
  };

  struct Hover {
    int column = -1;
    int index = -1;
  };

  Column buildColumn(const PresetNode &source, bool isRoot, int heightCap) const;
  bool isOnPathToCurrent(const PresetNode &folder) const;
  void addNodeRows(Column &column, const PresetNode &source) const;
  void addActionRows(Column &column) const;
  void addEmptyMessage(Column &column, bool isRoot) const;
  int chooseTop(int rootNaturalHeight);
  int availableHeight() const;
  void placeChild(Column &child, int openerRowTop) const;
  static int bodyHeightOf(const Column &column);
  int maxScrollOf(int column) const;
  int rowTop(int column, int index) const;
  void revealRow(int column, int index);
  void revealTicked(int column);
  bool scrollColumn(int column, int delta);
  int notesTopFor(int cardHeight) const;
  void layout();
  int firstVisible() const;
  juce::Rectangle<int> viewport(int column) const;
  // Visits the visible rows of a column; stops when the visitor returns true.
  void visitRows(int column,
                 const std::function<bool(const Row &, int,
                                          juce::Rectangle<int>)> &visit) const;
  const Row *rowAt(int column, int index) const;
  Hover hitRow(juce::Point<int> point) const;
  void updateHover(juce::Point<int> point);
  void openFolderColumn(int fromColumn, const PresetNode &folder,
                        int openerRowTop);
  void setNotes(const PresetNode *node);
  void repaintAll();
  void activate(const Row &row);

  Options options;
  std::vector<Column> columns;
  std::vector<juce::Rectangle<int>> columnRects;
  Hover hover;
  const PresetNode *notesNode = nullptr;
  juce::String notes;
  juce::Rectangle<int> notesRect;
  int top = 0;
  int anchorX = 0;
};

} // namespace analog::presets
