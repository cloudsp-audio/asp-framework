#include "TopBar.h"
#include "InputLog.h"

#include "AccessibleNames.h"
#include "OversamplingMenu.h"
#include "TopBarGlyphs.h"
#include "TopBarIconData.h"
#include "TopBarLayout.h"
#include "settings/UserSettings.h"
#include "ui/about/ProductActions.h"
#include "ui/about/ProductLinks.h"
#include "ui/about/SystemInfo.h"

namespace analog::topbar {

namespace {

const char *const inputId = "x_trim_in";
const char *const outputId = "x_trim_out";
const char *const mixId = "x_mix";
const char *const bypassId = "x_bypass";
constexpr int uiScaleChoices[] = {75, 85, 100, 150, 200};

juce::String ellipsis(const juce::String &text) {
  return text + juce::String::charToString(0x2026);
}

juce::RangedAudioParameter *parameterOf(juce::AudioProcessorValueTreeState &state,
                                        const char *id) {
  return dynamic_cast<juce::RangedAudioParameter *>(state.getParameter(id));
}

} // namespace

TopBar::TopBar(TopBarConfig configuration)
    : config(std::move(configuration)), abStrip(theme), rightStrip(theme),
      inputKnob(theme, "In"), outputKnob(theme, "Out"), mixKnob(theme, "Mix"),
      linkButton(theme, TopBarIconData::link_svg, TopBarIconData::link_svgSize,
                 metrics::iconLinkSize),
      powerButton(theme, TopBarIconData::power_svg,
                  TopBarIconData::power_svgSize, metrics::iconPowerSize),
      readout(theme) {
  setOpaque(true);
  buildPresetSection();
  buildAbSection();
  buildTrimSection();
  buildPowerButton();
  buildRightSection();
  setSize(1000, metrics::barHeight);
}

TopBar::~TopBar() {
  if (config.abSwitch != nullptr)
    config.abSwitch->removeListener(this);
}

void TopBar::buildPresetSection() {
  if (config.presets == nullptr)
    return;
  presetBar = std::make_unique<presets::PresetBar>(*config.presets, theme);
  presetBar->setHardwareAreaProvider([this] { return hardwareArea(); });
  addAndMakeVisible(*presetBar);
}

void TopBar::buildAbSection() {
  std::vector<BoxStrip::Cell> cells;
  const float edges[] = {layout::abLeft, layout::abMiddle, layout::abRight};
  for (int slot = 0; slot < 2; ++slot) {
    BoxStrip::Cell cell;
    cell.left = edges[slot];
    cell.right = edges[slot + 1];
    cell.active = slot == 0;
    cell.drawContent = [this, slot](juce::Graphics &g, juce::Rectangle<float> area,
                                    juce::Colour ink) {
      drawTextOnBaseline(g, fonts->font(Weight::bold, metrics::fontSize),
                         slot == 0 ? "A" : "B", area.getCentreX(),
                         metrics::boxTextBaseline, true, ink);
    };
    cell.onClick = [this, slot] {
      if (config.abSwitch != nullptr)
        config.abSwitch->select(slot);
    };
    cells.push_back(std::move(cell));
  }
  abStrip.setCells(std::move(cells));
  addAndMakeVisible(abStrip);
  if (config.abSwitch != nullptr) {
    config.abSwitch->addListener(this);
    refreshAbSlot();
  }
}

void TopBar::buildTrimSection() {
  struct Binding {
    ArcKnob &knob;
    const char *id;
    std::unique_ptr<juce::SliderParameterAttachment> &attachment;
  };
  for (auto &binding :
       {Binding{inputKnob, inputId, inputAttachment},
        Binding{outputKnob, outputId, outputAttachment},
        Binding{mixKnob, mixId, mixAttachment}}) {
    addAndMakeVisible(binding.knob);
    auto *parameter = parameterOf(config.state, binding.id);
    if (parameter == nullptr)
      continue;
    binding.attachment = std::make_unique<juce::SliderParameterAttachment>(
        *parameter, binding.knob);
    binding.knob.setGestureParameter(parameter);
    binding.knob.onReadoutShow = [this, &knob = binding.knob, id = binding.id] {
      showKnobReadout(knob, id);
    };
    binding.knob.onReadoutHide = [this] { hideKnobReadout(); };
    binding.knob.onDoubleClick = [this, &knob = binding.knob, id = binding.id] {
      openValueEntry(knob, id);
    };
  }
  inputKnob.setShiftSnapStep(1.0);
  outputKnob.setShiftSnapStep(1.0);
  mixKnob.setShiftSnapStep(10.0);
  inputKnob.setBipolar(true);
  outputKnob.setBipolar(true);
  layoutTrimSection();
  linkButton.setTitle("Link input and output trims");
  addAndMakeVisible(linkButton);
  trimLink = std::make_unique<TrimLinkController>(
      config.state, inputKnob, outputKnob, linkButton, config.trimLinkKey,
      config.trimLinkDefault);
}

void TopBar::layoutTrimSection() {
  inputKnob.placeAt(layout::inputKnobX);
  const float linkLeft = std::ceil(inputKnob.labelRight()) + layout::linkGap;
  const float linkSize = metrics::iconLinkSize;
  linkButton.placeAt({linkLeft + linkSize / 2.0f, layout::linkIconY});
  outputKnob.placeAt(linkLeft + linkSize + layout::linkGap +
                     metrics::knobOuterRadius);
  mixKnob.placeAt(outputKnob.labelRight() + layout::linkGap +
                  metrics::knobOuterRadius);
}

void TopBar::buildPowerButton() {
  powerButton.setTitle(tooltips::power);
  addAndMakeVisible(powerButton);
  auto *parameter = parameterOf(config.state, bypassId);
  if (parameter == nullptr)
    return;
  powerAttachment = std::make_unique<juce::ParameterAttachment>(
      *parameter, [this](float bypassed) { powerButton.setOn(bypassed < 0.5f); });
  powerAttachment->sendInitialUpdate();
  powerButton.onClick = [this] {
    powerAttachment->setValueAsCompleteGesture(powerButton.isOn() ? 1.0f : 0.0f);
  };
}

void TopBar::buildRightSection() {
  addAndMakeVisible(rightStrip);
  modeLabel = oversamplingButtonLabel(readOversamplingSettings(config.state.state));
  layoutRight();
}

void TopBar::layoutRight() {
  const float width = static_cast<float>(getWidth() > 0 ? getWidth() : 1000);
  BoxStrip::Cell hamburger;
  hamburger.right = width - layout::rightEdgeInset;
  hamburger.left = hamburger.right - layout::hamburgerWidth;
  hamburger.drawContent = [](juce::Graphics &g, juce::Rectangle<float> area,
                             juce::Colour ink) { drawHamburger(g, area, ink); };
  hamburger.onClick = [this] { openHamburgerMenu(); };

  BoxStrip::Cell mode;
  float widestText = 0.0f;
  for (const auto &text : oversamplingButtonLabelExtremes())
    widestText = std::max(
        widestText, fonts->textWidth(Weight::regular, metrics::fontSize, text));
  mode.right = hamburger.left - layout::elementGap;
  mode.left = mode.right - std::ceil(widestText + 2.0f * layout::modeTextPadding);
  mode.drawContent = [this](juce::Graphics &g, juce::Rectangle<float> area,
                            juce::Colour ink) {
    drawTextOnBaseline(g, fonts->font(Weight::regular, metrics::fontSize),
                       modeLabel, area.getCentreX(), metrics::boxTextBaseline,
                       true, ink);
  };
  mode.onClick = [this] { openOversamplingMenu(); };

  powerButton.placeAt({mode.left - layout::elementGap -
                           metrics::iconPowerSize / 2.0f,
                       metrics::barCentreY});
  rightStrip.setCells({mode, hamburger});
}

void TopBar::paint(juce::Graphics &g) {
  g.fillAll(theme.barBackground);
  g.setColour(theme.barSeparator);
  const float half = metrics::separatorWidth / 2.0f;
  g.fillRect(0.0f, static_cast<float>(getHeight()) - half,
             static_cast<float>(getWidth()), half);
}

void TopBar::parentHierarchyChanged() {
  if (auto *host = getParentComponent())
    if (readout.getParentComponent() != host)
      host->addChildComponent(readout);
  if (presetBar != nullptr)
    presetBar->setOverlayHost(getParentComponent());
}

juce::Rectangle<int> TopBar::hardwareArea() const {
  auto *host = getParentComponent();
  return host == nullptr ? juce::Rectangle<int>()
                         : host->getLocalBounds().withTrimmedTop(getBottom());
}

void TopBar::changeListenerCallback(juce::ChangeBroadcaster *) {
  refreshAbSlot();
}

void TopBar::refreshAbSlot() {
  if (config.abSwitch == nullptr)
    return;
  const int slot = config.abSwitch->activeSlot();
  abStrip.setCellActive(0, slot == 0);
  abStrip.setCellActive(1, slot == 1);
  if (presetBar != nullptr)
    presetBar->refresh();
}

void TopBar::refreshModeLabel() {
  const auto label = oversamplingButtonLabel(readOversamplingSettings(config.state.state));
  if (label == modeLabel)
    return;
  modeLabel = label;
  rightStrip.repaintCell(0);
}

void TopBar::refresh() {
  if (readoutKnob != nullptr && readout.isVisible())
    showKnobReadout(*readoutKnob, readoutParameterId);
  if (presetBar != nullptr)
    presetBar->refresh();
  trimLink->refresh();
  refreshModeLabel();
  if (menuLayer != nullptr && menuLayer->getMenu() != nullptr)
    menuLayer->getMenu()->refresh();
}

void TopBar::openMenu(std::unique_ptr<TopBarMenu> menu, int anchorRight) {
  auto *host = getParentComponent();
  if (host == nullptr || menuLayer != nullptr)
    return;
  const juce::Component::SafePointer<TopBar> self(this);
  menuLayer = std::make_unique<TopBarMenuLayer>(
      *host, theme, hardwareArea(), [self] {
        if (self != nullptr)
          self->releaseMenuLayerLater();
      });
  menuLayer->show(std::move(menu), anchorRight);
}

void TopBar::releaseMenuLayerLater() {
  const juce::Component::SafePointer<TopBar> self(this);
  juce::MessageManager::callAsync([self] {
    if (self != nullptr)
      self->menuLayer.reset();
  });
}

void TopBar::openOversamplingMenu() {
  const auto anchor = rightStrip.cellAreaInParent(0);
  openMenu(makeOversamplingMenu(theme, config.state, config.diagnostics,
                                [this] { menuLayer->close(); }),
           juce::roundToInt(anchor.getRight()));
}

void TopBar::openHamburgerMenu() {
  const auto close = [this] { menuLayer->close(); };
  const auto action = [](juce::String text, std::function<void()> onChoose,
                         bool closesMenu) {
    return MenuItem{std::move(text), {}, std::move(onChoose), closesMenu};
  };
  const auto inert = [&action](juce::String text) {
    return action(std::move(text), {}, false);
  };

  MenuItem scale = inert("UI Scale");
  for (const int percent : uiScaleChoices)
    scale.children.push_back(
        {juce::String(percent) + "%",
         [this, percent] { return config.uiScalePercent() == percent; },
         [this, percent] { config.setUiScalePercent(percent); }, true});

  MenuSection settings;
  settings.items.push_back(std::move(scale));
  if (config.gpuAccelerationAvailable && config.gpuAccelerationAvailable())
    settings.items.push_back(
        {"GPU Acceleration", [this] { return config.gpuAcceleration(); },
         [this] { config.setGpuAcceleration(!config.gpuAcceleration()); }, true});
  if (config.animations && config.setAnimations)
    settings.items.push_back(
        {"Animations", [this] { return config.animations(); },
         [this] { config.setAnimations(!config.animations()); }, true});
  settings.items.push_back(action(
      ellipsis("Save Settings as Default"),
      [this] { confirmSaveStartupDefaults(); }, true));

  MenuSection presetActions;
  presetActions.items.push_back(
      action("Copy A to B", [this] { copyAToB(); }, true));
  if (presetBar != nullptr) {
    presetActions.items.push_back(action(
        "Open Preset Folder", [this] { presetBar->openPresetsFolder(); }, true));
    presetActions.items.push_back(action(
        ellipsis("Change Preset Folder"),
        [this] { presetBar->chooseFolder(); }, true));
  }

  MenuSection help;
  if (config.manualFileName.isNotEmpty() || config.onlineManualUrl.isNotEmpty())
    help.items.push_back(action(
        "Manual",
        [name = config.manualFileName, url = config.onlineManualUrl] {
          about::openManual(name, url);
        },
        true));
  help.items.push_back(action(
      ellipsis("Report a Problem"), [this] { reportProblem(); }, true));
  // Licences & Credits is reached from the About box.
  help.items.push_back(
      action("About", [this] { openAbout(about::AboutOverlay::Page::about); }, true));
  if (config.repositoryUrl.isNotEmpty())
    help.items.push_back(
        action(ellipsis("Check for Updates"), [this] { checkForUpdates(); }, true));
  const auto addLink = [&](const juce::String &label, const juce::String &target) {
    if (target.isNotEmpty())
      help.items.push_back(action(label, [target] { about::openUrl(target); }, true));
  };
  addLink("Website", about::links::websiteUrl);
  addLink(ellipsis("Support Development"), about::links::supportUrl);

  std::vector<MenuSection> sections;
  sections.push_back(std::move(settings));
  sections.push_back(std::move(presetActions));
  sections.push_back(std::move(help));
  // Every section keeps the tick column, so all labels line up with the ticked ones.
  for (auto &section : sections)
    section.ticks = true;
  const auto anchor = rightStrip.cellAreaInParent(1);
  openMenu(std::make_unique<TopBarMenu>(theme, std::move(sections), close),
           juce::roundToInt(anchor.getRight()));
}

juce::String TopBar::startupDefaultsMessage() const {
  const auto oversampling = readOversamplingSettings(config.state.state);
  return "New instances of every " + juce::String(settings::companyName) +
         " plugin will start with: Real-time oversampling " +
         juce::String(oversampling.realtimeFactor) + "x (" +
         phaseName(oversampling.linearPhase) + "), Offline oversampling " +
         juce::String(oversampling.offlineFactor) + "x (" +
         phaseName(oversampling.offlineLinearPhase) + "), UI scale " +
         juce::String(config.uiScalePercent ? config.uiScalePercent() : 100) +
         "%" + gpuAccelerationText() + animationsText() +
         ". Existing projects keep their own settings.";
}

juce::String TopBar::animationsText() const {
  if (!config.animations)
    return {};
  return juce::String(", Animations ") + (config.animations() ? "On" : "Off");
}

juce::String TopBar::gpuAccelerationText() const {
  if (!config.gpuAccelerationAvailable || !config.gpuAccelerationAvailable())
    return {};
  return juce::String(", GPU Acceleration ") +
         (config.gpuAcceleration() ? "On" : "Off");
}

void TopBar::showDialogOverlay(std::unique_ptr<presets::PresetDialog> dialog) {
  auto *host = getParentComponent();
  if (host == nullptr || confirmOverlay != nullptr)
    return;
  const juce::Component::SafePointer<TopBar> self(this);
  confirmOverlay = std::make_unique<presets::PresetOverlay>(
      *host, dialogLook, hardwareArea(), [self] {
        if (self == nullptr)
          return;
        juce::MessageManager::callAsync([self] {
          if (self != nullptr)
            self->confirmOverlay.reset();
        });
      });
  confirmOverlay->showDialog(std::move(dialog));
}

void TopBar::confirmSaveStartupDefaults() {
  showDialogOverlay(presets::PresetDialog::confirm(
      dialogLook.theme,
      "Save oversampling, UI scale, GPU acceleration and animations as default?",
      startupDefaultsMessage(),
      [this] {
        if (config.onSaveStartupDefaults)
          config.onSaveStartupDefaults();
      }));
}

juce::String TopBar::systemInfoText() const {
  std::optional<bool> gpu;
  if (config.gpuAccelerationAvailable && config.gpuAccelerationAvailable())
    gpu = config.gpuAcceleration();
  return about::buildSystemInfo({*config.processor, config.state.state,
                                 config.uiScalePercent ? config.uiScalePercent() : 100, gpu});
}

juce::String TopBar::repositoryLink(const juce::String &path) const {
  return config.repositoryUrl.isEmpty() ? juce::String() : config.repositoryUrl + path;
}

void TopBar::reportProblem() {
  const auto title =
      "Problem report: " + config.processor->getName() + " " + about::productVersion();
  const auto body = "What happened, and what did you expect?\n\n\n" + systemInfoText();
  juce::SystemClipboard::copyTextToClipboard(title + "\n\n" + body);
  showDialogOverlay(presets::PresetDialog::notice(
      dialogLook.theme, "Report a Problem",
      "Details copied to the clipboard. Paste them into the report if the page does not "
      "fill in."));
  about::openUrl(about::reportLink(repositoryLink("/issues/new"), title, body));
}

// Runs only from the menu item or the About box: nothing is sent at load or on a timer.
void TopBar::checkForUpdates() {
  if (confirmOverlay == nullptr) {
    showDialogOverlay(presets::PresetDialog::notice(dialogLook.theme, "Check for Updates",
                                                    ellipsis("Checking for updates")));
    if (confirmOverlay != nullptr)
      updateCheckingNotice = confirmOverlay->getDialog();
  }
  if (updateCheckRunning)
    return;
  updateCheckRunning = true;
  updateChecker = std::make_unique<about::UpdateChecker>(
      config.repositoryUrl, about::productVersion(),
      [this](const about::UpdateResult &result) { showUpdateResult(result); });
}

void TopBar::showUpdateResult(const about::UpdateResult &result) {
  using Kind = about::UpdateResult::Kind;
  updateCheckRunning = false;
  const auto &look = dialogLook.theme;
  const auto title = juce::String("Check for Updates");
  const auto openPage = [page = result.page] { about::openUrl(page); };
  std::unique_ptr<presets::PresetDialog> dialog;
  switch (result.kind) {
  case Kind::newer:
    dialog = presets::PresetDialog::action(look, title,
                                           "Version " + result.version + " is available.",
                                           "Open Release Page", openPage);
    break;
  case Kind::latest:
    dialog = presets::PresetDialog::notice(
        look, title, "You have the latest version (" + about::productVersion() + ").");
    break;
  case Kind::noRelease:
    dialog = presets::PresetDialog::notice(look, title, "No release has been published yet.");
    break;
  case Kind::unreachable:
    dialog = presets::PresetDialog::action(
        look, title,
        "Could not reach GitHub. Check your internet connection and try again.",
        "Open Releases Page", openPage);
    break;
  }
  // Replaces the "Checking" note if it is still open; another open dialog is left alone.
  if (confirmOverlay == nullptr)
    showDialogOverlay(std::move(dialog));
  else if (updateCheckingNotice != nullptr &&
           confirmOverlay->getDialog() == updateCheckingNotice.getComponent())
    confirmOverlay->showDialog(std::move(dialog));
}

void TopBar::openAbout(about::AboutOverlay::Page page) {
  auto *host = getParentComponent();
  if (host == nullptr || aboutOverlay != nullptr)
    return;
  const auto dot = juce::String::charToString(0x00b7);
  const auto separator = " " + dot + " ";
  about::AboutOverlay::Info info;
  info.productName = config.processor->getName();
  info.versionLine = "Version " + about::productVersion() + separator + "built " + about::buildDate();
  info.environmentLine = about::formatName(*config.processor) + separator +
                         about::architectureName() + separator +
                         juce::SystemStats::getOperatingSystemName() + separator +
                         juce::String(juce::PluginHostType().getHostDescription());
  info.systemInfo = [this] { return systemInfoText(); };
  info.repositoryUrl = config.repositoryUrl;
  if (config.repositoryUrl.isNotEmpty())
    info.onVersionClicked = [this] { checkForUpdates(); };
  const juce::Component::SafePointer<TopBar> self(this);
  aboutOverlay = std::make_unique<about::AboutOverlay>(
      *host, dialogLook, std::move(info), page, [self] {
        if (self == nullptr)
          return;
        juce::MessageManager::callAsync([self] {
          if (self != nullptr)
            self->aboutOverlay.reset();
        });
      });
}

// The readout and the type-in box share this place: directly below the arc,
// centred on it. Just wide enough for the parameter's longest text (either end
// of its range, with or without a plus sign) plus a small even margin.
juce::Rectangle<int> TopBar::readoutBoundsFor(const ArcKnob &knob,
                                              const char *parameterId) const {
  constexpr int sidePadding = 3;
  constexpr int roundingSafety = 1;
  float widest = 0.0f;
  if (auto *parameter = parameterOf(config.state, parameterId)) {
    const auto low = displayText(*parameter, 0.0f);
    const auto high = displayText(*parameter, 1.0f);
    // A signed range (it reaches "-") may also show "+" before positive values.
    const bool signedRange = low.startsWith("-") || high.startsWith("-");
    for (const auto &text : {low, high, signedRange ? "+" + low.fromFirstOccurrenceOf("-", false, false) : low})
      widest = std::max(widest, fonts->textWidth(Weight::regular, metrics::fontSize, text));
  }
  const int width =
      static_cast<int>(std::ceil(widest)) + 2 * sidePadding + roundingSafety;
  const int y = juce::roundToInt(metrics::knobCentreY + metrics::knobOuterRadius);
  const int x = juce::jlimit(0, std::max(0, getWidth() - width),
                             juce::roundToInt(knob.centreX()) - width / 2);
  return {getX() + x, getY() + y, width, ValueReadout::height};
}

void TopBar::showKnobReadout(ArcKnob &knob, const char *parameterId) {
  ANALOG_UI_INPUT_LOG(juce::String("topbar readout SHOW ") + parameterId);
  auto *parameter = parameterOf(config.state, parameterId);
  if (parameter == nullptr || valueEntry != nullptr || getParentComponent() == nullptr)
    return;
  readoutKnob = &knob;
  readoutParameterId = parameterId;
  readout.show(readoutBoundsFor(knob, parameterId), displayText(*parameter));
}

void TopBar::hideKnobReadout() {
  ANALOG_UI_INPUT_LOG("topbar readout HIDE");
  readoutKnob = nullptr;
  readout.hide();
}

void TopBar::openValueEntry(ArcKnob &knob, const char *parameterId) {
  auto *host = getParentComponent();
  auto *parameter = parameterOf(config.state, parameterId);
  if (host == nullptr || parameter == nullptr || valueEntry != nullptr)
    return;
  ANALOG_UI_INPUT_LOG(juce::String("topbar openValueEntry ") + parameterId);
  hideKnobReadout();
  entryKnob = &knob;
  entryParameterId = parameterId;
  const juce::Component::SafePointer<TopBar> self(this);
  valueEntry = std::make_unique<ValueEntryBox>(
      theme, displayText(*parameter),
      [self, &knob, parameter](bool accepted, const juce::String &text) {
        if (self == nullptr)
          return;
        if (accepted)
          if (const auto normalised = parseTypedNormalised(*parameter, text)) {
            // Through the knob so the trim link mirrors it like a drag.
            parameter->beginChangeGesture();
            knob.setValue(parameter->convertFrom0to1(*normalised),
                          juce::sendNotificationSync);
            parameter->endChangeGesture();
          }
        self->closeValueEntryLater();
      });
  valueEntry->setBounds(readoutBoundsFor(knob, parameterId));
  host->addAndMakeVisible(*valueEntry);
  valueEntry->toFront(true);
  valueEntry->focusAndSelectAll();
}

void TopBar::closeValueEntryLater() {
  const juce::Component::SafePointer<TopBar> self(this);
  juce::MessageManager::callAsync([self] {
    if (self == nullptr)
      return;
    ANALOG_UI_INPUT_LOG("box deleted");
    self->valueEntry.reset();
    if (self->entryKnob != nullptr && self->entryKnob->isHovered())
      self->showKnobReadout(*self->entryKnob, self->entryParameterId);
  });
}

void TopBar::copyAToB() {
  if (config.abSwitch != nullptr)
    config.abSwitch->copyAToB();
}

} // namespace analog::topbar
