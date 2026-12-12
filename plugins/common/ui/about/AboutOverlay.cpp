#include "AboutOverlay.h"

#include "AboutData.h"
#include "LicenceText.h"
#include "ProductActions.h"
#include "ProductLinks.h"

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
const char *const companyName = "ClouDSP";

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

  updatesButton.onClick = [this] {
    if (info.onCheckForUpdates)
      info.onCheckForUpdates();
  };
  repositoryButton.onClick = [this] { openUrl(info.repositoryUrl); };
  copyButton.onClick = [this] { copyInfo(); };
  licencesButton.onClick = [this] { showPage(Page::licences); };
  backButton.onClick = [this] { showPage(Page::about); };
  closeButton.onClick = [this] { close(); };
  for (auto *child : std::initializer_list<juce::Component *>{
           &licenceText, &updatesButton, &repositoryButton, &copyButton, &licencesButton, &backButton, &closeButton})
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
  const bool hasRepository = info.repositoryUrl.isNotEmpty();
  updatesButton.setVisible(about && hasRepository);
  repositoryButton.setVisible(about && hasRepository);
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

// Left to right, centred on the card.
void AboutOverlay::placeButtons(std::initializer_list<juce::TextButton *> buttons, int y) {
  std::vector<int> widths;
  int total = -gap;
  for (auto *button : buttons) {
    widths.push_back(juce::GlyphArrangement::getStringWidthInt(fontOf(Weight::regular, 14.0f),
                                                               button->getButtonText()) +
                     32);
    total += widths.back() + gap;
  }
  int x = card.getCentreX() - total / 2;
  size_t i = 0;
  for (auto *button : buttons) {
    button->setBounds(x, y, widths[i], buttonHeight);
    x += widths[i++] + gap;
  }
}

void AboutOverlay::layoutAbout() {
  const int innerWidth = cardWidth - 2 * pad;
  const auto body = fontOf(Weight::regular, 13.0f);
  const juce::String copyrightStart = juce::String::fromUTF8("\xc2\xa9 2026 ");
  const juce::String copyright =
      copyrightStart + companyName + ". Free software under the GNU AGPL v3.";
  const bool hasRepository = info.repositoryUrl.isNotEmpty();
  const int buttonsHeight = hasRepository ? 2 * buttonHeight + gap : buttonHeight;

  struct Row {
    juce::String text;
    juce::Font font;
    int gapBefore;
    juce::Colour colour;
  };
  std::vector<Row> rows{{info.productName, fontOf(Weight::extraBold, 20.0f), gap, theme.dialogTitle},
                        {info.versionLine, body, 4, theme.dialogText},
                        {info.environmentLine, body, 2, theme.dialogText}};
  rows.push_back({copyright, body, 14, theme.dialogText});

  std::vector<int> heights;
  int textHeight = 0;
  for (const auto &row : rows) {
    heights.push_back(wrappedHeight(row.text, row.font, innerWidth));
    textHeight += row.gapBefore + heights.back();
  }
  // The logo is the only thing given up when the editor is too short for it.
  const bool showMark =
      3 * pad + markHeight + textHeight + buttonsHeight <= getHeight() - 2 * edgeMargin;

  blocks.clear();
  int y = pad;
  const int markWidth = juce::roundToInt(markHeight * markAspect);
  juce::Rectangle<int> relativeMark;
  if (showMark) {
    relativeMark = {(cardWidth - markWidth) / 2, y, markWidth, markHeight};
    y += markHeight;
  }
  for (size_t i = 0; i < rows.size(); ++i) {
    y += rows[i].gapBefore;
    blocks.push_back({rows[i].text, rows[i].font, rows[i].colour, {pad, y, innerWidth, heights[i]}});
    y += heights[i];
  }
  y += pad;
  const int buttonY = y;
  centreCard({0, 0, cardWidth, y + buttonsHeight + pad});

  const auto origin = card.getPosition();
  markArea = relativeMark + origin;
  for (auto &block : blocks)
    block.area += origin;

  // Hit areas assume one centred line, which the fixed card width gives these rows.
  const auto textWidth = [&body](const juce::String &text) {
    return juce::roundToInt(std::ceil(juce::GlyphArrangement::getStringWidth(body, text)));
  };
  const auto opens = [](const juce::String &url) { return [url] { openUrl(url); }; };
  const auto lineArea = [&textWidth](const Block &block) {
    return block.area.withSizeKeepingCentre(textWidth(block.text), block.area.getHeight());
  };
  const auto &copyrightArea = blocks.back().area;
  linkAreas.clear();
  if (!markArea.isEmpty())
    linkAreas.push_back({markArea, opens(links::websiteUrl)});
  linkAreas.push_back({{copyrightArea.getCentreX() - textWidth(copyright) / 2 + textWidth(copyrightStart),
                    copyrightArea.getY(), textWidth(companyName), copyrightArea.getHeight()},
                   opens(links::websiteUrl)});
  if (info.onCheckForUpdates)
    linkAreas.push_back({lineArea(blocks[1]), info.onCheckForUpdates});
  if (hasRepository)
    placeButtons({&updatesButton, &repositoryButton}, buttonY + origin.y);
  placeButtons({&copyButton, &licencesButton, &closeButton},
               buttonY + origin.y + buttonsHeight - buttonHeight);
}

void AboutOverlay::layoutLicences() {
  centreCard({0, 0, licenceCardWidth, licenceCardHeight});
  const int left = card.getX() + pad;
  const int innerWidth = card.getWidth() - 2 * pad;
  const int top = card.getY() + pad;
  blocks.clear();
  linkAreas.clear();
  blocks.push_back({juce::String::fromUTF8("Licences & Credits"), fontOf(Weight::bold, 16.0f),
                    theme.dialogTitle, {left, top, innerWidth, titleHeight}});
  const int buttonY = card.getBottom() - pad - buttonHeight;
  const int textTop = top + titleHeight + gap;
  licenceText.setBounds(left, textTop, innerWidth, buttonY - gap - textTop);
  placeButtons({&backButton, &closeButton}, buttonY);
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

const AboutOverlay::Link *AboutOverlay::linkAt(juce::Point<int> position) const {
  for (const auto &link : linkAreas)
    if (link.area.contains(position))
      return &link;
  return nullptr;
}

void AboutOverlay::mouseDown(const juce::MouseEvent &event) {
  if (const auto *link = linkAt(event.getPosition()))
    link->onClick();
  else if (!card.contains(event.getPosition()))
    close();
}

void AboutOverlay::mouseMove(const juce::MouseEvent &event) {
  setMouseCursor(linkAt(event.getPosition()) != nullptr ? juce::MouseCursor::PointingHandCursor
                                                        : juce::MouseCursor::NormalCursor);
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
