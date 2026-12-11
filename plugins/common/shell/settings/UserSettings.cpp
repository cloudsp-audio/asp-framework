#include "UserSettings.h"

namespace analog::settings {

UserSettings::UserSettings(juce::File settingsFile)
    : file_(std::move(settingsFile)), root_(new juce::DynamicObject()),
      values_(new juce::DynamicObject()) {}

UserSettings &UserSettings::shared() {
    static UserSettings instance(defaultFile());
    return instance;
}

juce::File UserSettings::defaultFile() {
#if JUCE_MAC
    const auto base = juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                          .getChildFile("Library/Application Support");
#else
    const auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#endif
    return base.getChildFile(companyName).getChildFile("settings.json");
}

void UserSettings::backUpBrokenFile() {
    const auto now = juce::Time::getCurrentTime();
    const auto stamp = now.formatted("%Y%m%d-%H%M%S") + "-" +
                       juce::String(now.getMilliseconds()).paddedLeft('0', 3);
    const auto base = file_.getFileName() + ".broken-" + stamp;
    auto backup = file_.getSiblingFile(base + ".bak");
    for (int suffix = 2; backup.exists(); ++suffix)
        backup = file_.getSiblingFile(base + "-" + juce::String(suffix) + ".bak");
    file_.copyFileTo(backup);
}

void UserSettings::reloadIfChanged() {
    const bool exists = file_.existsAsFile();
    const auto modified = exists ? file_.getLastModificationTime() : juce::Time();
    if (loaded_ && modified == loadedModified_)
        return;
    loaded_ = true;
    loadedModified_ = modified;
    root_ = new juce::DynamicObject();
    values_ = new juce::DynamicObject();
    if (!exists)
        return;

    const auto parsed = juce::JSON::parse(file_);
    const auto *object = parsed.getDynamicObject();
    if (object == nullptr) {
        backUpBrokenFile();
        return;
    }
    for (const auto &property : object->getProperties())
        root_->setProperty(property.name, property.value);
    if (const auto *stored = object->getProperty("values").getDynamicObject())
        for (const auto &property : stored->getProperties())
            values_->setProperty(property.name, property.value);
}

juce::var UserSettings::get(const juce::String &key) {
    reloadIfChanged();
    return values_->getProperty(key);
}

bool UserSettings::write() {
    const int storedVersion = static_cast<int>(root_->getProperty("schemaVersion"));
    root_->setProperty("schemaVersion", juce::jmax(storedVersion, schemaVersion));
    root_->setProperty("values", juce::var(values_.get()));
    if (!file_.getParentDirectory().createDirectory())
        return false;
    juce::TemporaryFile temporary(file_);
    if (!temporary.getFile().replaceWithText(juce::JSON::toString(juce::var(root_.get())), false,
                                             false, "\n"))
        return false;
    if (!temporary.overwriteTargetFileWithTemporary())
        return false;
    loadedModified_ = file_.getLastModificationTime();
    return true;
}

bool UserSettings::set(const juce::String &key, const juce::var &value) {
    reloadIfChanged();
    values_->setProperty(key, value);
    return write();
}

juce::String UserSettings::getString(const juce::String &key, const juce::String &fallback) {
    const auto value = get(key);
    return value.isString() ? value.toString() : fallback;
}

double UserSettings::getNumber(const juce::String &key, double fallback) {
    const auto value = get(key);
    return value.isInt() || value.isInt64() || value.isDouble() ? static_cast<double>(value)
                                                                 : fallback;
}

bool UserSettings::getBool(const juce::String &key, bool fallback) {
    const auto value = get(key);
    return value.isBool() ? static_cast<bool>(value) : fallback;
}

bool UserSettings::setString(const juce::String &key, const juce::String &value) {
    return set(key, value);
}

bool UserSettings::setNumber(const juce::String &key, double value) { return set(key, value); }

bool UserSettings::setBool(const juce::String &key, bool value) { return set(key, value); }

bool UserSettings::setValues(const juce::NamedValueSet &values) {
    if (values.isEmpty())
        return true;
    reloadIfChanged();
    for (const auto &value : values)
        values_->setProperty(value.name, value.value);
    return write();
}

} // namespace analog::settings
