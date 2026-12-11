#include "PresetBar.h"

#include "ui/topbar/TopBarGlyphs.h"
#include "ui/topbar/TopBarLayout.h"

namespace analog::presets {

namespace {

const char *const noPresetText = "-init-";
const char *const fallbackRootName = "Presets";
constexpr float nameSideReserve = 30.0f;
constexpr float dropChevronInset = 9.1f;
constexpr float underlineOffset = 2.0f;

juce::String quoted(const juce::String &text) { return "\"" + text + "\""; }

juce::String deleteConsequence() {
#if JUCE_MAC || JUCE_LINUX
  return "The preset file will be moved to the Trash.";
#else
  return "The preset file will be moved to the Recycle Bin.";
#endif
}

juce::String rootFolderNameOf(const PresetManager &manager) {
  const auto name = manager.userFolder().getFileName();
  return name.isEmpty() ? juce::String(fallbackRootName) : name;
}

} // namespace

PresetBar::PresetBar(PresetManager &manager, const topbar::Theme &theme)
    : topbar::BoxStrip(theme), manager(manager), lookAndFeel(theme) {
  std::vector<Cell> cells(3);
  cells[0] = {topbar::layout::presetPrevLeft, topbar::layout::presetNextLeft};
  cells[1] = {topbar::layout::presetNextLeft, topbar::layout::presetNameLeft};
  cells[2] = {topbar::layout::presetNameLeft, topbar::layout::presetNameRight};
  for (const bool previous : {true, false}) {
    Cell &cell = cells[previous ? 0 : 1];
    cell.drawContent = [previous](juce::Graphics &g, juce::Rectangle<float> area,
                                  juce::Colour ink) {
      topbar::drawChevron(g, area.getCentre(),
                          previous ? topbar::Direction::left
                                   : topbar::Direction::right,
                          ink);
    };
    cell.onClick = [this, previous] {
      if (previous)
        this->manager.loadPrevious();
      else
        this->manager.loadNext();
      refresh();
    };
  }
  cells[2].drawContent = [this](juce::Graphics &g, juce::Rectangle<float> area,
                                juce::Colour ink) { drawNameBox(g, area, ink); };
  cells[2].onClick = [this] { openMenu(); };
  setCells(std::move(cells));
  shownName = currentLabel();
  shownModified = manager.isModified();
}

PresetBar::~PresetBar() = default;

juce::String PresetBar::currentLabel() const {
  const auto name = manager.currentName();
  return name.isEmpty() ? juce::String(noPresetText) : name;
}

void PresetBar::refresh() {
  queueScanWarnings();
  showNextNotice();
  const auto name = currentLabel();
  const bool modified = manager.isModified();
  if (name == shownName && modified == shownModified)
    return;
  shownName = name;
  shownModified = modified;
  repaintCell(2);
}

void PresetBar::queueScanWarnings() {
  const auto warnings = manager.takeScanWarnings();
  const juce::String most(PresetManager::maxUserPresets);
  if (warnings.tooManyPresets)
    pendingNotices.push_back(
        {"Too many presets to show",
         "This preset folder holds more than " + most +
             " presets. Only the first " + most +
             " are listed. To see the rest, move some presets out or choose a "
             "different folder."});
  if (warnings.tooDeep)
    pendingNotices.push_back(
        {"Some folders are not shown",
         "Presets in folders more than " +
             juce::String(PresetManager::maxFolderDepth) +
             " levels deep are not listed. Move them closer to the top of the "
             "preset folder, or choose a different folder."});
}

void PresetBar::showNextNotice() {
  if (overlayHost == nullptr || overlay != nullptr || pendingNotices.empty())
    return;
  const auto notice = pendingNotices.front();
  pendingNotices.pop_front();
  ensureOverlay().showDialog(
      PresetDialog::notice(lookAndFeel.theme, notice.title, notice.message));
}

void PresetBar::drawNameBox(juce::Graphics &g, juce::Rectangle<float> area,
                            juce::Colour ink) {
  const auto font = fonts->font(topbar::Weight::regular, topbar::metrics::fontSize);
  const float room = area.getWidth() - 2.0f * nameSideReserve;
  const juce::String suffix = shownModified ? "*" : "";
  const auto name = topbar::ellipsised(
      font, shownName, room - juce::GlyphArrangement::getStringWidth(font, suffix));
  const float nameWidth = juce::GlyphArrangement::getStringWidth(font, name);
  const float total = nameWidth + juce::GlyphArrangement::getStringWidth(font, suffix);
  const float left = area.getCentreX() - total / 2.0f;
  topbar::drawTextOnBaseline(g, font, name + suffix, left,
                             topbar::metrics::presetNameBaseline, false, ink);
  if (shownModified) {
    const float y = topbar::metrics::presetNameBaseline + underlineOffset;
    g.drawLine(left, y, left + nameWidth, y, topbar::metrics::underlineStroke);
  }
  topbar::drawChevron(g, {area.getRight() - dropChevronInset, area.getCentreY()},
                      topbar::Direction::down, ink);
}

PresetOverlay &PresetBar::ensureOverlay() {
  if (overlay == nullptr) {
    const juce::Component::SafePointer<PresetBar> self(this);
    overlay = std::make_unique<PresetOverlay>(*overlayHost, lookAndFeel,
                                              hardwareArea ? hardwareArea()
                                                           : overlayHost->getLocalBounds(),
                                              [self] {
                                                if (self != nullptr)
                                                  self->releaseOverlayLater();
                                              });
    repaintCell(2);
  }
  return *overlay;
}

void PresetBar::releaseOverlayLater() {
  const juce::Component::SafePointer<PresetBar> self(this);
  juce::MessageManager::callAsync([self] {
    if (self == nullptr)
      return;
    self->overlay.reset();
    self->refresh();
    self->repaintCell(2);
  });
}

PresetNode PresetBar::currentUserPreset() const {
  const auto *current = manager.current();
  if (current == nullptr)
    return {};
  PresetNode copy = *current;
  copy.children.clear();
  return copy;
}

void PresetBar::openMenu() {
  if (overlayHost == nullptr || overlay != nullptr)
    return;
  manager.rescan();
  auto &layer = ensureOverlay();
  const juce::Component::SafePointer<PresetBar> self(this);

  PresetMenu::Options options;
  options.theme = lookAndFeel.theme;
  options.tree = manager.root();
  if (const auto *current = manager.current()) {
    options.hasCurrent = true;
    options.currentPath = current->relativePath;
  }
  options.userFolderMissing = manager.userFolderMissing();
  options.userFolderPath = manager.userFolder().getFullPathName();
  options.area = layer.getLocalBounds();
  options.anchor = overlayHost->getLocalArea(this, getLocalBounds());
  options.notesFor = [this](const PresetNode &node) {
    return manager.notesFor(node);
  };
  options.presetChosen = [self](const PresetNode &node) {
    if (self == nullptr)
      return;
    self->manager.load(node);
    if (self->overlay != nullptr)
      self->overlay->closeAll();
  };
  options.actionChosen = [self](PresetMenu::Action action) {
    if (self != nullptr)
      self->handleAction(action);
  };
  auto menu = std::make_unique<PresetMenu>(std::move(options));
  menu->openSelectedPath();
  layer.showMenu(std::move(menu));
}

void PresetBar::openSaveCard() {
  auto dialog = PresetDialog::newPreset(
      lookAndFeel.theme, rootFolderNameOf(manager), manager.currentName(),
      [this](const PresetDialog::NewPresetResult &result) {
        if (manager.saveAs(result.name, result.notes, result.folderPath))
          return;
        const auto folder = manager.userFolder().getChildFile(result.folderPath);
        pendingNotices.push_back(
            {"Preset not saved",
             "The preset could not be written to " + folder.getFullPathName() +
                 ". Check that the folder exists and that you are allowed to "
                 "save there."});
      });
  dialog->nameExists = [this](const juce::String &name,
                              const juce::String &folder) {
    return manager.userPresetExists(name, folder);
  };
  const auto saveFolder = manager.defaultSaveFolder();
  const auto relative = saveFolder.getRelativePathFrom(manager.userFolder())
                            .replace("\\", "/");
  if (relative != "." && !relative.startsWith(".."))
    dialog->setFolder(relative, saveFolder.getFileName());
  const juce::Component::SafePointer<PresetBar> self(this);
  const juce::Component::SafePointer<PresetDialog> pointer(dialog.get());
  dialog->onPickFolder = [self, pointer](juce::Rectangle<int> anchor) {
    if (self != nullptr)
      self->openFolderPicker(pointer, anchor);
  };
  ensureOverlay().showDialog(std::move(dialog));
}

void PresetBar::openFolderPicker(
    juce::Component::SafePointer<PresetDialog> dialog,
    juce::Rectangle<int> anchorInDialog) {
  if (dialog == nullptr || overlay == nullptr)
    return;
  const juce::Component::SafePointer<PresetBar> self(this);
  PresetMenu::Options options;
  options.theme = lookAndFeel.theme;
  options.mode = PresetMenu::Mode::folders;
  options.tree = manager.folderTree();
  options.tree.name = rootFolderNameOf(manager);
  options.selectedPath = dialog->getFolderPath();
  options.area = overlay->getLocalBounds();
  options.anchor = anchorInDialog.translated(dialog->getX(), dialog->getY());
  options.folderChosen = [self, dialog](const PresetNode &folder) {
    if (self == nullptr || dialog == nullptr || self->overlay == nullptr)
      return;
    dialog->setFolder(folder.relativePath, folder.name);
    self->overlay->closeFolderMenu();
  };
  auto menu = std::make_unique<PresetMenu>(std::move(options));
  menu->openSelectedPath();
  overlay->showFolderMenu(std::move(menu));
}

void PresetBar::handleAction(PresetMenu::Action action) {
  switch (action) {
  case PresetMenu::Action::save:
    openSaveCard();
    break;
  case PresetMenu::Action::deletePreset: {
    const PresetNode node = currentUserPreset();
    if (node.name.isEmpty())
      break;
    ensureOverlay().showDialog(PresetDialog::confirm(
        lookAndFeel.theme, "Delete " + quoted(node.name) + "?", deleteConsequence(),
        [this, node] { manager.remove(node); }, true));
    break;
  }
  case PresetMenu::Action::initialize:
    ensureOverlay().closeAll();
    manager.initialize();
    refresh();
    break;
  }
}

void PresetBar::chooseFolder() {
  chooser = std::make_unique<juce::FileChooser>(
      "Change preset folder", manager.userFolder(), juce::String(), true);
  const juce::Component::SafePointer<PresetBar> self(this);
  chooser->launchAsync(juce::FileBrowserComponent::openMode |
                           juce::FileBrowserComponent::canSelectDirectories,
                       [self](const juce::FileChooser &result) {
                         if (self == nullptr)
                           return;
                         const auto folder = result.getResult();
                         if (folder != juce::File() && folder.isDirectory())
                           self->confirmFolder(folder);
                       });
}

void PresetBar::confirmFolder(const juce::File &folder) {
  if (overlayHost == nullptr)
    return;
  ensureOverlay().showDialog(PresetDialog::confirm(
      lookAndFeel.theme, "Change preset folder?",
      "Presets will be loaded from and saved to " + folder.getFullPathName() +
          ". Presets in the old folder stay where they are.",
      [this, folder] { manager.setUserFolder(folder); }));
}

void PresetBar::openPresetsFolder() {
  const auto folder = manager.userFolder();
  folder.createDirectory();
  folder.startAsProcess();
}

} // namespace analog::presets
