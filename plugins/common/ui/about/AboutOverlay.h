#pragma once

#include "ui/presets/PresetLookAndFeel.h"

#include <functional>
#include <memory>
#include <vector>

namespace analog::about {

// Full-editor layer holding one card, either the About box or the scrollable
// Licences & Credits text. The logo and company name open the website; the version line and
// a button start the update check. Esc or a click outside the card closes it; the owner
// deletes it after onClosed. Never a window of its own.
class AboutOverlay : public juce::Component {
public:
  enum class Page { about, licences };

  struct Info {
    juce::String productName;
    juce::String versionLine;
    juce::String environmentLine;
    std::function<juce::String()> systemInfo;
    // Opened by the GitHub button; empty hides the GitHub and Check for Updates buttons.
    juce::String repositoryUrl;
    // Called by the Check for Updates button and the version line.
    std::function<void()> onCheckForUpdates;
  };

  AboutOverlay(juce::Component &host, presets::PresetLookAndFeel &lookAndFeel,
               Info info, Page startPage, std::function<void()> onClosed);

  ~AboutOverlay() override;

  void showPage(Page newPage);
  Page getPage() const { return page; }

  void paint(juce::Graphics &g) override;
  void mouseDown(const juce::MouseEvent &event) override;
  void mouseMove(const juce::MouseEvent &event) override;
  bool keyPressed(const juce::KeyPress &key) override;

private:
  struct Block {
    juce::String text;
    juce::Font font;
    juce::Colour colour;
    juce::Rectangle<int> area;
  };
  struct Link {
    juce::Rectangle<int> area;
    std::function<void()> onClick;
  };

  void layoutAbout();
  void layoutLicences();
  void centreCard(juce::Rectangle<int> size);
  void placeButtons(std::initializer_list<juce::TextButton *> buttons, int y);
  const Link *linkAt(juce::Point<int> position) const;
  void copyInfo();
  void close();

  const topbar::Theme &theme;
  Info info;
  std::function<void()> onClosed;
  Page page = Page::about;
  bool closing = false;
  std::unique_ptr<juce::Drawable> mark;
  std::vector<Block> blocks;
  std::vector<Link> linkAreas;
  juce::Rectangle<int> card;
  juce::Rectangle<int> markArea;
  juce::TextEditor licenceText;
  juce::TextButton updatesButton{"Check for Updates"};
  juce::TextButton repositoryButton{"GitHub"};
  juce::TextButton copyButton{"Copy Info"};
  juce::TextButton licencesButton{juce::String::fromUTF8("Licences & Credits")};
  juce::TextButton backButton{"Back"};
  juce::TextButton closeButton{"Close"};
};

} // namespace analog::about
