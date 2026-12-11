#include "InputLog.h"

#include <cstdio>
#include <cstdlib>
#include <typeinfo>

namespace analog::topbar::inputlog {

namespace {

std::FILE *openLog() {
  const char *path = std::getenv("ANALOG_UI_INPUT_LOG");
  return path != nullptr && *path != '\0' ? std::fopen(path, "ab") : nullptr;
}

std::FILE *&logFile() {
  static std::FILE *file = openLog();
  return file;
}

juce::String sourceName(const juce::MouseEvent &e) {
  if (e.source.isTouch())
    return "touch";
  return e.source.isPen() ? "pen" : "mouse";
}

class GlobalMouseLog : public juce::MouseListener {
public:
  void mouseDown(const juce::MouseEvent &e) override { log("down", e); }
  void mouseUp(const juce::MouseEvent &e) override { log("up", e); }
  void mouseDrag(const juce::MouseEvent &e) override { log("drag", e); }
  void mouseMove(const juce::MouseEvent &e) override { log("move", e); }
  void mouseEnter(const juce::MouseEvent &e) override { log("enter", e); }
  void mouseExit(const juce::MouseEvent &e) override { log("exit", e); }
  void mouseDoubleClick(const juce::MouseEvent &e) override { log("dblclick", e); }

private:
  static void log(const char *kind, const juce::MouseEvent &e) {
    write(juce::String("mouse ") + kind + " " + describe(e.eventComponent) +
          " pos=" + e.position.toString() + " clicks=" +
          juce::String(e.getNumberOfClicks()) + " src=" + sourceName(e) +
          " mods=" + juce::String(e.mods.getRawFlags()) +
          " evTime=" + juce::String(e.eventTime.toMilliseconds() % 100000) +
          " dist=" + juce::String(e.getDistanceFromDragStart()));
  }
};

} // namespace

bool enabled() {
  static const bool on = logFile() != nullptr;
  return on;
}

void write(const juce::String &line) {
  auto *file = logFile();
  if (file == nullptr)
    return;
  const auto now = juce::Time::getCurrentTime().toMilliseconds() % 100000;
  std::fprintf(file, "%05lld %s\n", static_cast<long long>(now), line.toRawUTF8());
  std::fflush(file);
}

void attachGlobalMouseLog() {
  static GlobalMouseLog listener;
  static bool attached = false;
  if (!enabled() || attached)
    return;
  attached = true;
  juce::Desktop::getInstance().addGlobalMouseListener(&listener);
}

juce::String describe(const juce::Component *component) {
  if (component == nullptr)
    return "null";
  return juce::String(typeid(*component).name()).replace("class ", "") + "@" +
         component->getBounds().toString();
}

} // namespace analog::topbar::inputlog
