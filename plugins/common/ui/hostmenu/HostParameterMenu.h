#pragma once

// Right-click on a knob or switch asks the DAW to show its own native menu for
// that parameter. Nothing of ours is shown; where the DAW has no such menu
// (Standalone, Ableton, Logic) it does nothing.

#include "ui/topbar/ArcKnob.h"
#include "ui/topbar/AccessibleNames.h"
#include "ui/topbar/IconButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace analog::hostmenu {

class HostParameterMenu : private juce::MouseListener {
public:
  // The device's own controls: returns the parameter a component stands for, or null.
  using DeviceParameterLookup =
      std::function<const juce::AudioProcessorParameter *(juce::Component &)>;

  HostParameterMenu(juce::AudioProcessorEditor &editorToServe,
                    juce::AudioProcessorValueTreeState &state, juce::String bypassParameterId,
                    DeviceParameterLookup deviceParameterLookup)
      : editor(editorToServe), apvts(state), bypassId(std::move(bypassParameterId)),
        deviceParameterFor(std::move(deviceParameterLookup)) {
    editor.addMouseListener(this, true);
  }
  ~HostParameterMenu() override { editor.removeMouseListener(this); }

private:
  void mouseDown(const juce::MouseEvent &e) override {
    if (!e.mods.isPopupMenu())
      return;
    auto *context = editor.getHostContext();
    if (context == nullptr)
      return;
    const auto *parameter = parameterFor(e.originalComponent);
    if (parameter == nullptr)
      return;
    if (auto menu = context->getContextMenuForParameter(parameter))
      menu->showNativeMenu(editor.getMouseXYRelative());
  }

  const juce::AudioProcessorParameter *parameterFor(juce::Component *component) const {
    for (auto *c = component; c != nullptr && c != &editor; c = c->getParentComponent()) {
      if (deviceParameterFor)
        if (const auto *parameter = deviceParameterFor(*c))
          return parameter;
      if (auto *arc = dynamic_cast<topbar::ArcKnob *>(c))
        return arc->hostParameter();
      if (auto *button = dynamic_cast<topbar::IconButton *>(c))
        return button->getTitle() == topbar::tooltips::power ? apvts.getParameter(bypassId)
                                                             : nullptr;
    }
    return nullptr;
  }

  juce::AudioProcessorEditor &editor;
  juce::AudioProcessorValueTreeState &apvts;
  juce::String bypassId;
  DeviceParameterLookup deviceParameterFor;
};

} // namespace analog::hostmenu
