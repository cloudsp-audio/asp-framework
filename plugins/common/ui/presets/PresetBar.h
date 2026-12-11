#pragma once

#include "PresetLookAndFeel.h"
#include "ui/topbar/BoxStrip.h"
#include "ui/topbar/TopBarFonts.h"
#include "PresetOverlay.h"
#include "presets/PresetManager.h"

#include <deque>

namespace analog::presets {

// Previous, next and name boxes of the top bar, sharing borders. Clicking the
// name opens the column menu as an overlay child of the host component (the
// editor's scaled content); the arrows step through presets without opening
// it. The overlay is created on open and deleted on close, so nothing but this
// bar stays in memory.
class PresetBar : public topbar::BoxStrip {
public:
  PresetBar(PresetManager &manager, const topbar::Theme &theme);
  ~PresetBar() override;

  // The component the overlay is added to; it must cover the whole editor.
  void setOverlayHost(juce::Component *host) { overlayHost = host; }
  // The part of the host the overlay darkens (the hardware under the bar).
  void setHardwareAreaProvider(std::function<juce::Rectangle<int>()> provider) {
    hardwareArea = std::move(provider);
  }

  // Picks up preset name or modified-flag changes and shows pending notices
  // (scan warnings, save errors) one at a time; called by the editor's single
  // timer and after the overlay closes (which follows every save, delete and
  // folder change).
  void refresh();
  void openMenu();

  // Snapshot helpers.
  PresetOverlay *getOverlay() const { return overlay.get(); }
  void openSaveCard();
  void openPresetsFolder();
  void chooseFolder();

private:
  juce::String currentLabel() const;
  void drawNameBox(juce::Graphics &g, juce::Rectangle<float> area,
                   juce::Colour ink);
  void queueScanWarnings();
  void showNextNotice();

  PresetOverlay &ensureOverlay();
  void releaseOverlayLater();
  void handleAction(PresetMenu::Action action);
  void openFolderPicker(juce::Component::SafePointer<PresetDialog> dialog,
                        juce::Rectangle<int> anchorInDialog);
  void confirmFolder(const juce::File &folder);
  PresetNode currentUserPreset() const;

  PresetManager &manager;
  PresetLookAndFeel lookAndFeel;
  juce::Component::SafePointer<juce::Component> overlayHost;
  std::unique_ptr<PresetOverlay> overlay;
  std::unique_ptr<juce::FileChooser> chooser;
  juce::SharedResourcePointer<topbar::TopBarFonts> fonts;
  std::function<juce::Rectangle<int>()> hardwareArea;
  juce::String shownName;
  bool shownModified = false;
  struct Notice {
    juce::String title;
    juce::String message;
  };
  std::deque<Notice> pendingNotices;
};

} // namespace analog::presets
