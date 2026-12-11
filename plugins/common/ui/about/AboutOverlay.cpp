#include "AboutOverlay.h"

#include "AboutData.h"
#include "LicenceText.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace analog::about {

namespace {

constexpr int cardWidth = 420;
constexpr int licenceCardWidth = 560;
constexpr int licenceCardHeight = 420;
constexpr int edgeMargin = 8;
constexpr int pad = 20;
constexpr int gap = 8;
constexpr int buttonHeight = 28;
constexpr int markHeight = 36;
constexpr int titleHeight = 24;
constexpr float markAspect = 119.997f / 86.998f;
constexpr int copiedFeedbackMs = 1500;

using topbar::Weight;

juce::Font fontOf(Weight weight, float size) {
  return presets::PresetLookAndFeel::font(weight, size);
}

juce::AttributedString attributedText(const juce::String &text, const juce::Font &font,
                                      juce::Colour colour) {
  juce::AttributedString attributed;
  attributed.append(text, font, colour);
  attributed.setWordWrap(juce::AttributedString::byWord);
  attributed.setJustification(juce::Justification::centredTop);
  return attributed;
}

int wrappedHeight(const juce::String &text, const juce::Font &font, int width) {
  juce::TextLayout layout;
  layout.createLayout(attributedText(text, font, juce::Colours::white),
                      static_cast<float>(width));
  return static_cast<int>(std::ceil(layout.getHeight()));
}

} // namespace

AboutOverlay::AboutOverlay(juce::Component &host, presets::PresetLookAndFeel &lookAndFeel,
                           Info infoToShow, Page startPage, std::function<void()> closedCallback)
    : theme(lookAndFeel.theme), info(std::move(infoToShow)), onClosed(std::move(closedCallback)) {
  setLookAndFeel(&lookAndFeel);
  setWantsKeyboardFocus(true);
  setColour(juce::ScrollBar::thumbColourId, theme.scrollThumb);
  mark = juce::Drawable::createFromImageData(AboutData::cloudspmarkreversed_svg,
                                             AboutData::cloudspmarkreversed_svgSize);

  licenceText.setMultiLine(true, true);
  licenceText.setReadOnly(true);
  licenceText.setCaretVisible(false);
  licenceText.setFont(fontOf(Weight::regular, 12.0f));
  licenceText.setText(buildLicenceText(), juce::dontSendNotification);
  licenceText.moveCaretToTop(false);

  copyButton.onClick = [this] { copyInfo(); };
  licencesButton.onClick = [this] { showPage(Page::licences); };
  backButton.onClick = [this] { showPage(Page::about); };
  closeButton.onClick = [this] { close(); };
  for (auto *child : std::initializer_list<juce::Component *>{
           &licenceText, &copyButton, &licencesButton, &backButton, &closeButton})
    addChildComponent(*child);

  setBounds(host.getLocalBounds());
  host.addAndMakeVisible(*this);
  toFront(false);
  showPage(startPage);
  grabKeyboardFocus();
}

AboutOverlay::~AboutOverlay() { setLookAndFeel(nullptr); }

void AboutOverlay::showPage(Page newPage) {
  page = newPage;
  const bool about = page == Page::about;
  copyButton.setVisible(about);
  licencesButton.setVisible(about);
  licenceText.setVisible(!about);
  backButton.setVisible(!about);
  closeButton.setVisible(true);
  if (about)
    layoutAbout();
  else
    layoutLicences();
  repaint();
}

// The overlay covers the editor's unscaled content, so a card that fits here
// fits at every UI scale.
void AboutOverlay::centreCard(juce::Rectangle<int> size) {
  const auto room = getLocalBounds().reduced(edgeMargin);
  card = size.withSize(std::min(size.getWidth(), room.getWidth()),
                       std::min(size.getHeight(), room.getHeight()))
             .withCentre(room.getCentre());
}

void AboutOverlay::placeButtons(std::initializer_list<juce::TextButton *> buttons, int y) {
  int right = card.getRight() - pad;
  for (auto *button : buttons) {
    const int width =
        juce::GlyphArrangement::getStringWidthInt(fontOf(Weight::regular, 14.0f),
                                                  button->getButtonText()) +
        32;
    button->setBounds(right - width, y, width, buttonHeight);
    right -= width + gap;
  }
}

void AboutOverlay::layoutAbout() {
  const int innerWidth = cardWidth - 2 * pad;
  const auto body = fontOf(Weight::regular, 13.0f);
  const juce::String copyright =
      juce::String::fromUTF8("\xc2\xa9 2026 ClouDSP. Free software under the GNU AGPL v3.");

  struct Row {
    juce::String text;
    juce::Font font;
    int gapBefore;
  };
  const Row rows[] = {{info.productName, fontOf(Weight::extraBold, 20.0f), gap},
                      {info.versionLine, body, 4},
                      {info.environmentLine, body, 2},
                      {copyright, body, 14}};

  int heights[std::size(rows)];
  int textHeight = 0;
  for (size_t i = 0; i < std::size(rows); ++i) {
    heights[i] = wrappedHeight(rows[i].text, rows[i].font, innerWidth);
    textHeight += rows[i].gapBefore + heights[i];
  }
  // The logo is the only thing given up when the editor is too short for it.
  const bool showMark =
      3 * pad + markHeight + textHeight + buttonHeight <= getHeight() - 2 * edgeMargin;

  blocks.clear();
  int y = pad;
  const int markWidth = juce::roundToInt(markHeight * markAspect);
  juce::Rectangle<int> relativeMark;
  if (showMark) {
    relativeMark = {(cardWidth - markWidth) / 2, y, markWidth, markHeight};
    y += markHeight;
  }
  for (size_t i = 0; i < std::size(rows); ++i) {
    y += rows[i].gapBefore;
    blocks.push_back({rows[i].text, rows[i].font, i == 0 ? theme.dialogTitle : theme.dialogText,
                      {pad, y, innerWidth, heights[i]}});
    y += heights[i];
  }
  y += pad;
  const int buttonY = y;
  centreCard({0, 0, cardWidth, y + buttonHeight + pad});

  const auto origin = card.getPosition();
  markArea = relativeMark + origin;
  for (auto &block : blocks)
    block.area += origin;
  placeButtons({&closeButton, &licencesButton, &copyButton}, buttonY + origin.y);
}

void AboutOverlay::layoutLicences() {
  centreCard({0, 0, licenceCardWidth, licenceCardHeight});
  const int left = card.getX() + pad;
  const int innerWidth = card.getWidth() - 2 * pad;
  const int top = card.getY() + pad;
  blocks.clear();
  blocks.push_back({juce::String::fromUTF8("Licences & Credits"), fontOf(Weight::bold, 16.0f),
                    theme.dialogTitle, {left, top, innerWidth, titleHeight}});
  const int buttonY = card.getBottom() - pad - buttonHeight;
  const int textTop = top + titleHeight + gap;
  licenceText.setBounds(left, textTop, innerWidth, buttonY - gap - textTop);
  placeButtons({&closeButton, &backButton}, buttonY);
}

void AboutOverlay::paint(juce::Graphics &g) {
  g.fillAll(theme.dialogScrim);
  presets::PresetLookAndFeel::drawCard(g, card, theme);
  if (page == Page::about) {
    if (mark != nullptr && !markArea.isEmpty())
      mark->drawWithin(g, markArea.toFloat(), juce::RectanglePlacement::centred, 1.0f);
    for (const auto &block : blocks)
      attributedText(block.text, block.font, block.colour).draw(g, block.area.toFloat());
    return;
  }
  for (const auto &block : blocks) {
    g.setColour(block.colour);
    g.setFont(block.font);
    g.drawText(block.text, block.area, juce::Justification::centredLeft);
  }
}

void AboutOverlay::mouseDown(const juce::MouseEvent &event) {
  if (!card.contains(event.getPosition()))
    close();
}

bool AboutOverlay::keyPressed(const juce::KeyPress &key) {
  if (key == juce::KeyPress::escapeKey)
    close();
  return true;
}

void AboutOverlay::copyInfo() {
  if (info.systemInfo)
    juce::SystemClipboard::copyTextToClipboard(info.systemInfo());
  copyButton.setButtonText("Copied");
  const juce::Component::SafePointer<juce::TextButton> button(&copyButton);
  juce::Timer::callAfterDelay(copiedFeedbackMs, [button] {
    if (button != nullptr)
      button->setButtonText("Copy Info");
  });
}

void AboutOverlay::close() {
  if (closing)
    return;
  closing = true;
  setVisible(false);
  if (onClosed)
    onClosed();
}

} // namespace analog::about
