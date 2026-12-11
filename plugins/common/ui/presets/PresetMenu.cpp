#include "PresetMenu.h"

#include <algorithm>
#include <cmath>

namespace analog::presets {

namespace {

constexpr int margin = 6;
constexpr int padding = 4;
constexpr int minColumnWidth = 120;
constexpr int maxColumnWidth = 240;
constexpr int notesWidth = 200;
constexpr int notesPadding = 8;
constexpr int notesGap = 4;
constexpr int minColumnHeight = 80;
constexpr float notesFontSize = 13.0f;
constexpr int messagePadding = 12;
constexpr int messageTextWidth = maxColumnWidth - 2 * messagePadding;

int rowHeightOf(bool separator) {
  return separator ? PresetLookAndFeel::separatorHeight
                   : PresetLookAndFeel::rowHeight;
}

bool hasSubfolders(const PresetNode &node) {
  return std::any_of(node.children.begin(), node.children.end(),
                     [](const PresetNode &child) { return child.isFolder; });
}

juce::AttributedString notesText(const juce::String &notes,
                                 const topbar::Theme &theme) {
  juce::AttributedString text;
  text.append(notes, PresetLookAndFeel::font(topbar::Weight::regular, notesFontSize), theme.notesText);
  text.setWordWrap(juce::AttributedString::byWord);
  return text;
}

int notesTextHeight(const juce::String &notes, const topbar::Theme &theme) {
  juce::TextLayout layout;
  layout.createLayout(notesText(notes, theme),
                      static_cast<float>(notesWidth - 2 * notesPadding));
  return static_cast<int>(std::ceil(layout.getHeight()));
}

juce::Font messageFont(bool heading) {
  return PresetLookAndFeel::font(heading ? topbar::Weight::bold
                                         : topbar::Weight::regular,
                                 topbar::metrics::fontSize);
}

// Keeps both ends of a long path and drops characters from the middle.
juce::String shortenMiddle(const juce::String &text, const juce::Font &font,
                           int maxWidth) {
  const auto fits = [&](const juce::String &candidate) {
    return juce::GlyphArrangement::getStringWidth(font, candidate) <= maxWidth;
  };
  if (fits(text))
    return text;
  const juce::String ellipsis = juce::String::charToString(0x2026);
  for (int keep = text.length() - 1; keep > 0; --keep) {
    const int head = (keep + 1) / 2;
    const auto candidate = text.substring(0, head) + ellipsis +
                           text.substring(text.length() - (keep - head));
    if (fits(candidate))
      return candidate;
  }
  return ellipsis;
}

juce::AttributedString messageText(const juce::String &heading,
                                   const juce::StringArray &bodyLines,
                                   const topbar::Theme &theme) {
  juce::AttributedString text;
  text.setJustification(juce::Justification::centredTop);
  text.setWordWrap(juce::AttributedString::byWord);
  text.setLineSpacing(3.0f);
  text.append(heading, messageFont(true), theme.rowText);
  for (const auto &line : bodyLines)
    text.append("\n" + line, messageFont(false), theme.rowTextDisabled);
  return text;
}

} // namespace

PresetMenu::PresetMenu(Options newOptions) : options(std::move(newOptions)) {
  setOpaque(false);
  Column root = buildColumn(options.tree, true, 1 << 20);
  const int natural = root.height;
  const int cap = chooseTop(natural);
  root.height = std::min(natural, cap);
  root.top = top;
  anchorX = std::clamp(
      options.anchor.getX(), options.area.getX() + margin,
      std::max(options.area.getX() + margin,
               options.area.getRight() - margin - root.width));
  columns.push_back(std::move(root));
  layout();
  revealTicked(0);
}

int PresetMenu::availableHeight() const {
  return std::max(minColumnHeight, options.area.getHeight() - 2 * margin);
}

void PresetMenu::placeChild(Column &child, int openerRowTop) const {
  const int topLimit = options.area.getY() + margin;
  const int bottomLimit = options.area.getBottom() - margin;
  int y = std::min(openerRowTop - padding, bottomLimit - child.height);
  y = std::max(y, topLimit);
  child.top = y;
  child.height =
      std::min(child.height, std::max(minColumnHeight, bottomLimit - y));
}

int PresetMenu::bodyHeightOf(const Column &column) {
  int height = column.messageHeight;
  for (const auto &row : column.rows)
    height += rowHeightOf(row.separator);
  return height;
}

int PresetMenu::maxScrollOf(int column) const {
  return std::max(0, bodyHeightOf(columns[static_cast<size_t>(column)]) -
                         viewport(column).getHeight());
}

int PresetMenu::rowTop(int column, int index) const {
  const auto &col = columns[static_cast<size_t>(column)];
  int y = viewport(column).getY() - col.scroll;
  for (int i = 0; i < index; ++i)
    y += rowHeightOf(col.rows[static_cast<size_t>(i)].separator);
  return y;
}

void PresetMenu::revealRow(int column, int index) {
  auto &col = columns[static_cast<size_t>(column)];
  const auto body = viewport(column);
  const int rowHeight =
      rowHeightOf(col.rows[static_cast<size_t>(index)].separator);
  const int offset = rowTop(column, index) + col.scroll - body.getY();
  if (offset + rowHeight <= body.getHeight())
    return;
  col.scroll = std::clamp(offset - (body.getHeight() - rowHeight) / 2, 0,
                          maxScrollOf(column));
}

void PresetMenu::revealTicked(int column) {
  const auto &rows = columns[static_cast<size_t>(column)].rows;
  const auto ticked = std::find_if(rows.begin(), rows.end(),
                                   [](const Row &row) { return row.ticked; });
  if (ticked != rows.end())
    revealRow(column, static_cast<int>(ticked - rows.begin()));
}

bool PresetMenu::scrollColumn(int column, int delta) {
  auto &col = columns[static_cast<size_t>(column)];
  const int next = std::clamp(col.scroll + delta, 0, maxScrollOf(column));
  if (next == col.scroll)
    return false;
  col.scroll = next;
  return true;
}

int PresetMenu::chooseTop(int natural) {
  const int below = options.area.getBottom() - margin -
                    (options.anchor.getBottom() + 2);
  const int above =
      (options.anchor.getY() - 2) - (options.area.getY() + margin);
  if (natural <= below) {
    top = options.anchor.getBottom() + 2;
    return below;
  }
  if (natural <= above) {
    top = options.anchor.getY() - 2 - natural;
    return natural;
  }
  const int cap = std::max(minColumnHeight, std::max(below, above));
  top = below >= above ? options.anchor.getBottom() + 2
                       : options.anchor.getY() - 2 - cap;
  top = std::max(top, options.area.getY() + margin);
  return cap;
}

bool PresetMenu::isOnPathToCurrent(const PresetNode &folder) const {
  return options.hasCurrent &&
         options.currentPath.startsWith(folder.relativePath + "/");
}

void PresetMenu::addNodeRows(Column &column, const PresetNode &source) const {
  const bool folderMode = options.mode == Mode::folders;
  if (folderMode && &source == &options.tree) {
    Row self;
    self.text = source.name + " (top level)";
    self.node = &source;
    self.ticked = options.selectedPath == source.relativePath;
    column.rows.push_back(self);
    if (hasSubfolders(source)) {
      Row divider;
      divider.separator = true;
      column.rows.push_back(divider);
    }
  }
  for (const bool folders : {true, false})
    for (const auto &child : source.children) {
      if (child.isFolder != folders || (folderMode && !child.isFolder))
        continue;
      Row row;
      row.text = child.name;
      row.node = &child;
      if (child.isFolder) {
        row.arrow = folderMode ? hasSubfolders(child) : true;
        row.ticked = folderMode ? child.relativePath == options.selectedPath
                                : isOnPathToCurrent(child);
      } else {
        row.ticked = options.hasCurrent &&
                     child.relativePath == options.currentPath;
      }
      column.rows.push_back(row);
    }
}

void PresetMenu::addEmptyMessage(Column &column, bool isRoot) const {
  if (options.mode != Mode::presets)
    return;
  const bool missing = isRoot && options.userFolderMissing;
  if (!missing && !column.rows.empty())
    return;
  if (missing) {
    if (!column.rows.empty()) {
      Row divider;
      divider.separator = true;
      column.rows.push_back(divider);
    }
    column.message = messageText(
        "Preset folder not found",
        {shortenMiddle(options.userFolderPath, messageFont(false),
                       messageTextWidth),
         "Reconnect the drive, or pick another folder with Change Preset "
         "Folder in the main menu."},
        options.theme);
  } else {
    column.message = messageText(
        "No presets here yet",
        {"Save a preset to add it to this folder, or pick another folder "
         "with Change Preset Folder in the main menu."},
        options.theme);
  }
  juce::TextLayout layout;
  layout.createLayout(column.message, static_cast<float>(messageTextWidth));
  column.messageHeight =
      static_cast<int>(std::ceil(layout.getHeight())) + 2 * messagePadding;
}

void PresetMenu::addActionRows(Column &column) const {
  Row separator;
  separator.separator = true;
  column.footer.push_back(separator);
  const bool userPreset = options.hasCurrent;
  const struct {
    juce::String text;
    Action action;
    bool enabled;
  } actions[] = {
      {"Initialize Preset", Action::initialize, true},
      {juce::String(juce::CharPointer_UTF8("Save\xe2\x80\xa6")), Action::save, true},
      {"Delete", Action::deletePreset, userPreset},
  };
  for (const auto &entry : actions) {
    Row row;
    row.text = entry.text;
    row.hasAction = true;
    row.action = entry.action;
    row.enabled = entry.enabled;
    column.footer.push_back(row);
  }
}

PresetMenu::Column PresetMenu::buildColumn(const PresetNode &source,
                                           bool isRoot, int heightCap) const {
  Column column;
  column.source = &source;
  addNodeRows(column, source);
  addEmptyMessage(column, isRoot);
  if (isRoot && options.mode == Mode::presets)
    addActionRows(column);

  int width = isRoot ? std::max(minColumnWidth, options.anchor.getWidth())
                     : minColumnWidth;
  if (column.messageHeight > 0)
    width = maxColumnWidth;
  int bodyHeight = column.messageHeight;
  int footerHeight = 0;
  for (const auto &row : column.rows) {
    bodyHeight += rowHeightOf(row.separator);
    width = std::max(width, PresetLookAndFeel::idealRowWidth(row.text, row.ticked,
                                                             row.arrow));
  }
  for (const auto &row : column.footer) {
    footerHeight += rowHeightOf(row.separator);
    width = std::max(width,
                     PresetLookAndFeel::idealRowWidth(row.text, false, false));
  }
  column.width = std::min(width, maxColumnWidth);
  column.height = std::min(2 * padding + bodyHeight + footerHeight, heightCap);
  return column;
}

int PresetMenu::firstVisible() const {
  return std::max(0, columnCount() - maxVisibleColumns);
}

int PresetMenu::notesTopFor(int cardHeight) const {
  const Row *hovered = rowAt(hover.column, hover.index);
  const bool aligned = hovered != nullptr && hovered->node == notesNode;
  const int rowY = aligned ? rowTop(hover.column, hover.index)
                           : columns.back().top;
  const int topLimit = options.area.getY() + margin;
  const int bottomLimit = options.area.getBottom() - margin;
  return std::max(topLimit, std::min(rowY, bottomLimit - cardHeight));
}

void PresetMenu::layout() {
  const auto &area = options.area;
  columnRects.assign(columns.size(), {});
  const int start = firstVisible();
  bool leftward = false;
  int previousX = anchorX;
  int previousRight = anchorX;
  for (int i = start; i < columnCount(); ++i) {
    const int width = columns[static_cast<size_t>(i)].width;
    int x = anchorX;
    if (i > start) {
      x = leftward ? previousX - width : previousRight;
      if (!leftward && x + width > area.getRight() - margin) {
        leftward = true;
        x = previousX - width;
      }
      x = std::clamp(x, area.getX() + margin,
                     std::max(area.getX() + margin,
                              area.getRight() - margin - width));
    }
    columnRects[static_cast<size_t>(i)] = {
        x, columns[static_cast<size_t>(i)].top, width,
        columns[static_cast<size_t>(i)].height};
    previousX = x;
    previousRight = x + width;
  }

  juce::Rectangle<int> bounds;
  int minX = area.getRight();
  int maxRight = area.getX();
  for (int i = start; i < columnCount(); ++i) {
    const auto rect = columnRects[static_cast<size_t>(i)];
    bounds = bounds.isEmpty() ? rect : bounds.getUnion(rect);
    minX = std::min(minX, rect.getX());
    maxRight = std::max(maxRight, rect.getRight());
  }

  notesRect = {};
  if (notes.isNotEmpty()) {
    const int fullHeight = notesTextHeight(notes, options.theme) + 2 * notesPadding;
    const int notesTop = notesTopFor(fullHeight);
    const int height = std::min(
        fullHeight, std::max(minColumnHeight,
                             area.getBottom() - margin - notesTop));
    int x = maxRight + notesGap;
    if (x + notesWidth > area.getRight() - margin)
      x = minX - notesGap - notesWidth;
    x = std::clamp(x, area.getX() + margin,
                   std::max(area.getX() + margin,
                            area.getRight() - margin - notesWidth));
    notesRect = {x, notesTop, notesWidth, height};
    bounds = bounds.getUnion(notesRect);
  }
  setBounds(bounds);
  repaintAll();
}

void PresetMenu::repaintAll() { repaint(); }

juce::Rectangle<int> PresetMenu::viewport(int column) const {
  const auto &col = columns[static_cast<size_t>(column)];
  int footerHeight = 0;
  for (const auto &row : col.footer)
    footerHeight += rowHeightOf(row.separator);
  auto rect = columnRects[static_cast<size_t>(column)].reduced(0, padding);
  rect.removeFromBottom(footerHeight);
  return rect;
}

void PresetMenu::visitRows(
    int column,
    const std::function<bool(const Row &, int, juce::Rectangle<int>)> &visit)
    const {
  const auto &col = columns[static_cast<size_t>(column)];
  const auto colRect = columnRects[static_cast<size_t>(column)];
  const auto body = viewport(column);
  int y = body.getY() - col.scroll;
  int index = 0;
  for (const auto &row : col.rows) {
    const int height = rowHeightOf(row.separator);
    const juce::Rectangle<int> rect(colRect.getX(), y, colRect.getWidth(),
                                    height);
    if (rect.getBottom() > body.getY() && rect.getY() < body.getBottom() &&
        visit(row, index, rect))
      return;
    y += height;
    ++index;
  }
  int footerHeight = 0;
  for (const auto &row : col.footer)
    footerHeight += rowHeightOf(row.separator);
  y = colRect.getBottom() - padding - footerHeight;
  for (const auto &row : col.footer) {
    const int height = rowHeightOf(row.separator);
    if (visit(row, index,
              {colRect.getX(), y, colRect.getWidth(), height}))
      return;
    y += height;
    ++index;
  }
}

const PresetMenu::Row *PresetMenu::rowAt(int column, int index) const {
  if (column < 0 || column >= columnCount() || index < 0)
    return nullptr;
  const auto &col = columns[static_cast<size_t>(column)];
  const auto bodySize = static_cast<int>(col.rows.size());
  if (index < bodySize)
    return &col.rows[static_cast<size_t>(index)];
  const auto footerIndex = static_cast<size_t>(index - bodySize);
  return footerIndex < col.footer.size() ? &col.footer[footerIndex] : nullptr;
}

PresetMenu::Hover PresetMenu::hitRow(juce::Point<int> point) const {
  for (int c = firstVisible(); c < columnCount(); ++c) {
    if (!columnRects[static_cast<size_t>(c)].contains(point))
      continue;
    Hover found{c, -1};
    visitRows(c, [&](const Row &row, int index, juce::Rectangle<int> rect) {
      if (row.separator || !rect.contains(point))
        return false;
      found.index = index;
      return true;
    });
    return found;
  }
  return {};
}

void PresetMenu::openFolderColumn(int fromColumn, const PresetNode &folder,
                                  int openerRowTop) {
  const auto next = static_cast<size_t>(fromColumn + 1);
  if (columns.size() > next && columns[next].source == &folder)
    return;
  columns.resize(next);
  Column child = buildColumn(folder, false, availableHeight());
  placeChild(child, openerRowTop);
  columns.push_back(std::move(child));
  layout();
}

void PresetMenu::setNotes(const PresetNode *node) {
  if (node == notesNode)
    return;
  notesNode = node;
  notes = node != nullptr && options.notesFor
              ? options.notesFor(*node).trim()
              : juce::String();
  layout();
}

void PresetMenu::updateHover(juce::Point<int> point) {
  const Hover found = hitRow(point);
  if (found.column != hover.column || found.index != hover.index) {
    hover = found;
    repaintAll();
  }
  if (found.column < 0 || found.index < 0)
    return;
  const Row *row = rowAt(found.column, found.index);
  if (row == nullptr)
    return;
  if (row->node != nullptr && row->arrow) {
    openFolderColumn(found.column, *row->node,
                     rowTop(found.column, found.index));
  } else if (columns.size() > static_cast<size_t>(found.column) + 1) {
    columns.resize(static_cast<size_t>(found.column) + 1);
    layout();
  }
  const bool isPreset = options.mode == Mode::presets &&
                        row->node != nullptr && !row->node->isFolder;
  setNotes(isPreset ? row->node : nullptr);
}

void PresetMenu::activate(const Row &row) {
  if (!row.enabled)
    return;
  if (row.hasAction) {
    if (options.actionChosen)
      options.actionChosen(row.action);
  } else if (row.node != nullptr) {
    if (options.mode == Mode::folders) {
      if (options.folderChosen)
        options.folderChosen(*row.node);
    } else if (!row.node->isFolder && options.presetChosen) {
      options.presetChosen(*row.node);
    }
  }
}

void PresetMenu::mouseMove(const juce::MouseEvent &event) {
  updateHover(event.getPosition() + getPosition());
}

void PresetMenu::mouseDrag(const juce::MouseEvent &event) {
  updateHover(event.getPosition() + getPosition());
}

void PresetMenu::mouseExit(const juce::MouseEvent &) {
  if (hover.column >= 0) {
    hover = {};
    repaintAll();
  }
}

void PresetMenu::mouseUp(const juce::MouseEvent &event) {
  const Hover found = hitRow(event.getPosition() + getPosition());
  if (const Row *row = rowAt(found.column, found.index))
    activate(*row);
}

void PresetMenu::mouseWheelMove(const juce::MouseEvent &event,
                                const juce::MouseWheelDetails &wheel) {
  const auto point = event.getPosition() + getPosition();
  for (int c = firstVisible(); c < columnCount(); ++c) {
    const auto rect = columnRects[static_cast<size_t>(c)];
    if (!rect.contains(point))
      continue;
    if (!scrollColumn(c, -juce::roundToInt(wheel.deltaY * 120.0f)))
      return;
    if (columns.size() > static_cast<size_t>(c) + 1) {
      columns.resize(static_cast<size_t>(c) + 1);
      layout();
    } else {
      repaint(rect - getPosition());
    }
    updateHover(point);
    return;
  }
}

bool PresetMenu::hitTest(int x, int y) {
  const juce::Point<int> point(x + getX(), y + getY());
  if (notesRect.contains(point))
    return true;
  for (int c = firstVisible(); c < columnCount(); ++c)
    if (columnRects[static_cast<size_t>(c)].contains(point))
      return true;
  return false;
}

void PresetMenu::paint(juce::Graphics &g) {
  g.setOrigin(-getPosition());
  for (int c = firstVisible(); c < columnCount(); ++c) {
    const auto rect = columnRects[static_cast<size_t>(c)];
    PresetLookAndFeel::drawCard(g, rect, options.theme);
    const auto &col = columns[static_cast<size_t>(c)];
    const PresetNode *openChild =
        static_cast<size_t>(c) + 1 < columns.size()
            ? columns[static_cast<size_t>(c) + 1].source
            : nullptr;
    const auto body = viewport(c);
    visitRows(c, [&](const Row &row, int index, juce::Rectangle<int> rowRect) {
      const juce::Graphics::ScopedSaveState state(g);
      const bool inBody = index < static_cast<int>(col.rows.size());
      if (inBody)
        g.reduceClipRegion(body);
      if (row.separator) {
        PresetLookAndFeel::drawSeparator(g, rowRect, options.theme);
        return false;
      }
      PresetLookAndFeel::drawRow(
          g, rowRect,
          {row.text, hover.column == c && hover.index == index,
           row.arrow && row.node == openChild && openChild != nullptr,
           row.ticked, row.arrow, row.enabled},
          options.theme);
      return false;
    });
    if (col.messageHeight > 0) {
      const juce::Graphics::ScopedSaveState state(g);
      g.reduceClipRegion(body);
      const int y = rowTop(c, static_cast<int>(col.rows.size()));
      col.message.draw(g, juce::Rectangle<int>(rect.getX(), y, rect.getWidth(),
                                               col.messageHeight)
                              .reduced(messagePadding)
                              .toFloat());
    }
    const int bodyHeight = bodyHeightOf(col);
    if (bodyHeight > body.getHeight()) {
      const float ratio = static_cast<float>(body.getHeight()) / bodyHeight;
      const int thumb = std::max(16, juce::roundToInt(body.getHeight() * ratio));
      const int travel = body.getHeight() - thumb;
      const int maxScroll = bodyHeight - body.getHeight();
      const int y = body.getY() + travel * col.scroll / std::max(1, maxScroll);
      g.setColour(options.theme.scrollThumb);
      g.fillRect(rect.getRight() - 4, y, 3, thumb);
    }
  }
  if (!notesRect.isEmpty()) {
    PresetLookAndFeel::drawCard(g, notesRect, options.theme);
    notesText(notes, options.theme).draw(
        g, notesRect.reduced(notesPadding).toFloat());
  }
}

void PresetMenu::openPath(const juce::StringArray &folderNames) {
  for (const auto &name : folderNames) {
    const int last = columnCount() - 1;
    const auto &rows = columns[static_cast<size_t>(last)].rows;
    const auto match =
        std::find_if(rows.begin(), rows.end(), [&](const Row &row) {
          return row.node != nullptr && row.arrow && row.node->name == name;
        });
    if (match == rows.end())
      break;
    const int index = static_cast<int>(match - rows.begin());
    revealRow(last, index);
    openFolderColumn(last, *match->node, rowTop(last, index));
  }
  revealTicked(columnCount() - 1);
}

void PresetMenu::openSelectedPath() {
  const bool folderMode = options.mode == Mode::folders;
  if (!folderMode && !options.hasCurrent)
    return;
  auto names = juce::StringArray::fromTokens(
      folderMode ? options.selectedPath : options.currentPath, "/", "");
  names.removeEmptyStrings();
  if (!folderMode && !names.isEmpty())
    names.remove(names.size() - 1);
  openPath(names);
}

void PresetMenu::hoverPreset(const juce::String &name) {
  const int last = columnCount() - 1;
  const auto &col = columns[static_cast<size_t>(last)];
  for (size_t i = 0; i < col.rows.size(); ++i)
    if (col.rows[i].node != nullptr &&
        col.rows[i].node->name == name) {
      hover = {last, static_cast<int>(i)};
      setNotes(col.rows[i].node);
      repaintAll();
      return;
    }
}

} // namespace analog::presets
