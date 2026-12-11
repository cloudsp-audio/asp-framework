#pragma once

#include <juce_core/juce_core.h>

namespace analog::settings {

// Single source of the company name (also read by the plugin CMakeLists for COMPANY_NAME).
inline constexpr const char *companyName = "ClouDSP";

// Per-user settings shared by all plugins: <user app-data>/<companyName>/settings.json.
// Format: {"schemaVersion": 1, "values": {key: string|number|bool, ...}}.
// Message thread only. The file is re-read when its modification time changes, written
// atomically (temp file + rename), and unknown keys and unknown top-level fields are kept.
// A file that cannot be parsed is copied to settings.json.broken-<time>.bak and treated as
// empty; it is only replaced by the next successful write, after that backup exists.
// A newer schemaVersion is read normally and its version number is preserved on write.
// A missing file or parent folder is created by the first successful write (setter returns
// true). Read-only: the setter returns false and the value stays in memory.
// Backups are never overwritten: the name has milliseconds plus a numeric suffix if needed.
class UserSettings {
  public:
    static constexpr int schemaVersion = 1;

    explicit UserSettings(juce::File settingsFile);
    static UserSettings &shared();
    static juce::File defaultFile();

    juce::File file() const { return file_; }

    juce::String getString(const juce::String &key, const juce::String &fallback = {});
    double getNumber(const juce::String &key, double fallback = 0.0);
    bool getBool(const juce::String &key, bool fallback = false);

    bool setString(const juce::String &key, const juce::String &value);
    bool setNumber(const juce::String &key, double value);
    bool setBool(const juce::String &key, bool value);
    // Several values with one file write; nothing is written when values is empty.
    bool setValues(const juce::NamedValueSet &values);

  private:
    void reloadIfChanged();
    void backUpBrokenFile();
    juce::var get(const juce::String &key);
    bool set(const juce::String &key, const juce::var &value);
    bool write();

    juce::File file_;
    juce::DynamicObject::Ptr root_;
    juce::DynamicObject::Ptr values_;
    juce::Time loadedModified_;
    bool loaded_ = false;
};

} // namespace analog::settings
