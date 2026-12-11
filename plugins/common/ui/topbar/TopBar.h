#pragma once

#include "AbSwitch.h"
#include "ArcKnob.h"
#include "BoxStrip.h"
#include "IconButton.h"
#include "OversamplingDiagnostics.h"
#include "TopBarMenuLayer.h"
#include "ValueEntry.h"
#include "ValueReadout.h"
#include "TrimLinkController.h"
#include "ui/about/AboutOverlay.h"
#include "ui/about/UpdateCheck.h"
#include "presets/PresetManager.h"
#include "ui/presets/PresetBar.h"
#include "ui/presets/PresetOverlay.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

namespace analog::topbar {

struct TopBarConfig {
  juce::AudioProcessorValueTreeState &state;
  // Required: source of the plugin name, format and sample rate in the system info.
  juce::AudioProcessor *processor = nullptr;
  // Null leaves the preset section out.
  presets::PresetManager *presets = nullptr;
  // Null keeps A shown and B inert.
  AbSwitch *abSwitch = nullptr;
  OversamplingDiagnosticsProvider diagnostics;
  std::function<int()> uiScalePercent;
  std::function<void(int)> setUiScalePercent;
  // Empty or returning false hides the GPU Acceleration item.
  std::function<bool()> gpuAccelerationAvailable;
  std::function<bool()> gpuAcceleration;
  std::function<void(bool)> setGpuAcceleration;
  // Empty hides the Animations item.
  std::function<bool()> animations;
  std::function<void(bool)> setAnimations;
  std::function<void()> onSaveStartupDefaults;
  // The local manual (looked up only when Manual is chosen) and the page opened when it
  // is absent. Both empty hide the Manual item.
  juce::String manualFileName;
  juce::String onlineManualUrl;
  // The plugin's GitHub repository: Check for Updates (menu item and the About box's version
  // line) asks for its newest release, Report a Problem opens its /issues/new page and the
  // About box links to it. Empty hides the first and leaves the others without a link.
  juce::String repositoryUrl;
  // Required: the state-tree key of the trim link.
  juce::Identifier trimLinkKey;
  bool trimLinkDefault = false;
  Theme theme;
};

// The shared extras bar: presets, A/B, In/Out/Mix with link, power,
// oversampling and the hamburger menu. 1000 x 40 logical px, drawn at the editor's UI
// scale. Menus open as a layer on the parent (the editor's content), which
// must cover bar and hardware.
class TopBar : public juce::Component, private juce::ChangeListener {
public:
  explicit TopBar(TopBarConfig config);
  ~TopBar() override;

  // Picks up everything that cannot notify; called by the editor's one timer.
  void refresh();

  void paint(juce::Graphics &g) override;
  void parentHierarchyChanged() override;

  // Snapshot helpers.
  void openOversamplingMenu();
  void openHamburgerMenu();
  presets::PresetBar *getPresetBar() const { return presetBar.get(); }
  TopBarMenuLayer *getMenuLayer() const { return menuLayer.get(); }
  void openAboutBox() { openAbout(about::AboutOverlay::Page::about); }

private:
  struct PowerBinding;

  void buildPresetSection();
  void buildAbSection();
  void buildTrimSection();
  void layoutTrimSection();
  void buildPowerButton();
  void buildRightSection();
  void layoutRight();
  void changeListenerCallback(juce::ChangeBroadcaster *) override;
  void refreshAbSlot();
  void refreshModeLabel();
  void openMenu(std::unique_ptr<TopBarMenu> menu, int anchorRight);
  juce::Rectangle<int> hardwareArea() const;
  void releaseMenuLayerLater();
  void copyAToB();
  void confirmSaveStartupDefaults();
  juce::String startupDefaultsMessage() const;
  juce::String gpuAccelerationText() const;
  juce::String animationsText() const;
  void showDialogOverlay(std::unique_ptr<presets::PresetDialog> dialog);
  juce::String systemInfoText() const;
  juce::String repositoryLink(const juce::String &path) const;
  void reportProblem();
  void checkForUpdates();
  void showUpdateResult(const about::UpdateResult &result);
  void openAbout(about::AboutOverlay::Page page);
  void openValueEntry(ArcKnob &knob, const char *parameterId);
  void closeValueEntryLater();
  juce::Rectangle<int> readoutBoundsFor(const ArcKnob &knob, const char *parameterId) const;
  void showKnobReadout(ArcKnob &knob, const char *parameterId);
  void hideKnobReadout();

  TopBarConfig config;
  Theme &theme = config.theme;
  juce::SharedResourcePointer<TopBarFonts> fonts;
  std::unique_ptr<presets::PresetBar> presetBar;
  BoxStrip abStrip;
  BoxStrip rightStrip;
  ArcKnob inputKnob, outputKnob, mixKnob;
  IconButton linkButton, powerButton;
  std::unique_ptr<juce::SliderParameterAttachment> inputAttachment,
      outputAttachment, mixAttachment;
  std::unique_ptr<juce::ParameterAttachment> powerAttachment;
  std::unique_ptr<TrimLinkController> trimLink;
  std::unique_ptr<TopBarMenuLayer> menuLayer;
  presets::PresetLookAndFeel dialogLook{theme};
  std::unique_ptr<presets::PresetOverlay> confirmOverlay;
  juce::Component::SafePointer<presets::PresetDialog> updateCheckingNotice;
  bool updateCheckRunning = false;
  std::unique_ptr<about::AboutOverlay> aboutOverlay;
  std::unique_ptr<ValueEntryBox> valueEntry;
  ValueReadout readout;
  juce::Component::SafePointer<ArcKnob> entryKnob;
  const char *entryParameterId = nullptr;
  ArcKnob *readoutKnob = nullptr;
  const char *readoutParameterId = nullptr;
  juce::String modeLabel;
  // Last member, so it is destroyed first: its thread is joined before anything its
  // result callback touches goes away.
  std::unique_ptr<about::UpdateChecker> updateChecker;
};

} // namespace analog::topbar
