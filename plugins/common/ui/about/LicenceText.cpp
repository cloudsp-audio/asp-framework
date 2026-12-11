#include "LicenceText.h"

#include "AboutData.h"

namespace analog::about {

namespace {

struct Licence {
  const char *library;
  const char *data;
  int size;
};

juce::String sectionFor(const Licence &licence) {
  const juce::String rule(juce::String::repeatedString("=", 60));
  return rule + "\n" + licence.library + "\n" + rule + "\n\n" +
         juce::String::createStringFromData(licence.data, licence.size).trim();
}

} // namespace

juce::String buildLicenceText() {
  const Licence licences[] = {
      {"JUCE", AboutData::Licence_Juce_txt, AboutData::Licence_Juce_txtSize},
      {"VST3 SDK", AboutData::Licence_Vst3Sdk_txt, AboutData::Licence_Vst3Sdk_txtSize},
      {"CLAP", AboutData::Licence_Clap_txt, AboutData::Licence_Clap_txtSize},
      {"clap-juce-extensions", AboutData::Licence_ClapJuceExtensions_txt,
       AboutData::Licence_ClapJuceExtensions_txtSize},
      {"Manrope (font)", AboutData::Licence_Manrope_txt, AboutData::Licence_Manrope_txtSize},
      {"HIIR", AboutData::Licence_Hiir_txt, AboutData::Licence_Hiir_txtSize},
  };
  juce::String text = "VST is a registered trademark of Steinberg Media Technologies GmbH.";
  for (const auto &licence : licences)
    text += "\n\n\n" + sectionFor(licence);
  return text + "\n";
}

} // namespace analog::about
