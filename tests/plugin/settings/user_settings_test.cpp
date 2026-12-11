// Shared user settings (plugins/common/shell/settings/UserSettings.{h,cpp},
// namespace analog::settings).
//
// Requirements and sources (the preset backend v2 job, 2026-11-23, and the UserSettings.h
// contract; structural checks, no tolerances):
// 1. Format {"schemaVersion": 1, "values": {...}}; string, number and bool values round-trip
//    through a fresh instance.
// 2. First run: a missing file (and a missing parent folder) gives fallbacks; a setter creates it.
// 3. Unknown keys and unknown top-level fields are kept on write.
// 4. Atomic writes: no temp files left behind; the file parses after every write.
// 5. Broken file: read as empty (fallbacks), copied to settings.json.broken-<time>.bak, not
//    replaced until the next successful write; an existing backup is never overwritten.
// 6. Read-only file: setters return false, the value is kept in memory, the file is unchanged.
// 7. Newer schemaVersion: read normally, version and unknown fields preserved on write.
// 8. Shared between plugins: a change written by another instance is seen, and two instances
//    writing different keys lose neither (re-read when the modification time changes).
// Only temp folders are used; the real per-user settings file is never touched.
#include "UserSettings.h"

#include <catch2/catch_test_macros.hpp>

using analog::settings::UserSettings;

namespace {

class TempFolder
{
public:
    TempFolder()
        : folder(juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getChildFile("analog_settings_test_" + juce::Uuid().toDashedString()))
    {
        folder.createDirectory();
    }
    ~TempFolder()
    {
        for (const auto& f : folder.findChildFiles(juce::File::findFiles, true))
            f.setReadOnly(false);
        folder.deleteRecursively();
    }
    const juce::File folder;
};

juce::var parseFile(const juce::File& file)
{
    juce::var parsed;
    REQUIRE(juce::JSON::parse(file.loadFileAsString(), parsed).wasOk());
    REQUIRE(parsed.isObject());
    return parsed;
}

juce::Array<juce::File> backupsIn(const juce::File& folder)
{
    return folder.findChildFiles(juce::File::findFiles, false, "settings.json.broken-*.bak");
}

} // namespace

TEST_CASE("Settings round-trip in the documented format", "[settings_round_trip]")
{
    TempFolder temp;
    const auto file = temp.folder.getChildFile("settings.json");
    {
        UserSettings settings(file);
        CHECK(settings.file() == file);
        CHECK(settings.setString("presets.folder.a", "C:/x/y"));
        CHECK(settings.setNumber("ui.scale", 1.25));
        CHECK(settings.setBool("trim.link", true));
    }
    UserSettings reread(file);
    CHECK(reread.getString("presets.folder.a") == "C:/x/y");
    CHECK(reread.getNumber("ui.scale") == 1.25);
    CHECK(reread.getBool("trim.link"));
    CHECK(reread.getString("absent", "fallback") == "fallback");
    CHECK(reread.getNumber("absent", 7.5) == 7.5);
    CHECK(reread.getBool("absent", true));

    const auto json = parseFile(file);
    CHECK(static_cast<int>(json["schemaVersion"]) == UserSettings::schemaVersion);
    CHECK(UserSettings::schemaVersion == 1);
    REQUIRE(json["values"].isObject());
    CHECK(json["values"]["presets.folder.a"].toString() == "C:/x/y");
}

TEST_CASE("A missing settings file or folder works on first run", "[settings_missing]")
{
    TempFolder temp;
    const auto file = temp.folder.getChildFile("Not Yet/Created/settings.json");
    UserSettings settings(file);
    CHECK(settings.getString("k", "fb") == "fb");
    CHECK_FALSE(file.exists());
    CHECK(settings.setString("k", "v"));
    CHECK(file.existsAsFile());
    CHECK(UserSettings(file).getString("k") == "v");
}

TEST_CASE("Unknown keys and fields survive a write; writes leave no temp files",
          "[settings_unknown_keys]")
{
    TempFolder temp;
    const auto file = temp.folder.getChildFile("settings.json");
    REQUIRE(file.replaceWithText(R"({"schemaVersion": 1, "values": {"other.plugin": "keep me",
        "other.number": 3}, "extraTop": {"nested": [1, 2]}})"));

    UserSettings settings(file);
    CHECK(settings.getString("other.plugin") == "keep me");
    for (int i = 0; i < 20; ++i)
    {
        REQUIRE(settings.setNumber("counter", i));
        const auto json = parseFile(file);
        CHECK(static_cast<int>(json["values"]["counter"]) == i);
    }

    const auto json = parseFile(file);
    CHECK(json["values"]["other.plugin"].toString() == "keep me");
    CHECK(static_cast<int>(json["values"]["other.number"]) == 3);
    REQUIRE(json["extraTop"].isObject());
    CHECK(json["extraTop"]["nested"].size() == 2);

    const auto leftovers = temp.folder.findChildFiles(juce::File::findFilesAndDirectories, false);
    REQUIRE(leftovers.size() == 1);
    CHECK(leftovers[0] == file);
}

TEST_CASE("A broken file gives defaults and is backed up before it is replaced",
          "[settings_broken]")
{
    TempFolder temp;
    const auto file = temp.folder.getChildFile("settings.json");
    const juce::String brokenText = "{\"schemaVersion\": 1, \"values\": {\"k\": \"v\"";
    REQUIRE(file.replaceWithText(brokenText));

    {
        UserSettings settings(file);
        CHECK(settings.getString("k", "fb") == "fb");
        CHECK(file.loadFileAsString() == brokenText);
        const auto backups = backupsIn(temp.folder);
        REQUIRE(backups.size() == 1);
        CHECK(backups[0].loadFileAsString() == brokenText);

        CHECK(settings.setString("fresh", "yes"));
        CHECK(parseFile(file)["values"]["fresh"].toString() == "yes");
        CHECK(backups[0].loadFileAsString() == brokenText);
    }

    SECTION("a second broken file never overwrites the first backup")
    {
        const juce::String secondBroken = "\x01\x02 not json at all";
        REQUIRE(file.replaceWithText(secondBroken));
        UserSettings settings(file);
        CHECK(settings.getString("fresh", "fb") == "fb");

        const auto backups = backupsIn(temp.folder);
        bool firstKept = false;
        bool secondKept = false;
        for (const auto& b : backups)
        {
            firstKept = firstKept || b.loadFileAsString() == brokenText;
            secondKept = secondKept || b.loadFileAsString() == secondBroken;
        }
        CHECK(firstKept);
        CHECK(secondKept);
    }
}

TEST_CASE("A read-only file keeps values in memory and is not changed", "[settings_read_only]")
{
    TempFolder temp;
    const auto file = temp.folder.getChildFile("settings.json");
    {
        UserSettings writer(file);
        REQUIRE(writer.setString("k", "original"));
    }
    const auto before = file.loadFileAsString();
    REQUIRE(file.setReadOnly(true));

    UserSettings settings(file);
    CHECK(settings.getString("k") == "original");
    CHECK_FALSE(settings.setString("k", "changed"));
    CHECK(settings.getString("k") == "changed");
    CHECK_FALSE(settings.setBool("b", true));
    CHECK(settings.getBool("b"));
    CHECK(file.loadFileAsString() == before);
    CHECK(backupsIn(temp.folder).isEmpty());
}

TEST_CASE("A newer schema version is read and preserved", "[settings_newer_schema]")
{
    TempFolder temp;
    const auto file = temp.folder.getChildFile("settings.json");
    REQUIRE(file.replaceWithText(
        R"({"schemaVersion": 7, "values": {"k": "v", "future.key": {"deep": true}}, "future": true})"));

    UserSettings settings(file);
    CHECK(settings.getString("k") == "v");
    CHECK(settings.setString("mine", "x"));

    const auto json = parseFile(file);
    CHECK(static_cast<int>(json["schemaVersion"]) == 7);
    CHECK(static_cast<bool>(json["future"]));
    CHECK(json["values"]["k"].toString() == "v");
    CHECK(json["values"]["future.key"].isObject());
    CHECK(json["values"]["mine"].toString() == "x");
    CHECK(backupsIn(temp.folder).isEmpty());
}

TEST_CASE("Two instances share the file without losing each other's keys", "[settings_shared]")
{
    TempFolder temp;
    const auto file = temp.folder.getChildFile("settings.json");
    UserSettings first(file);
    UserSettings second(file);
    CHECK(first.getString("a", "fb") == "fb");
    CHECK(second.getString("b", "fb") == "fb");

    // Change detection is by modification time; a gap keeps two writes from sharing a timestamp.
    const auto gap = [] { juce::Thread::sleep(50); };
    REQUIRE(first.setString("a", "from first"));
    gap();
    CHECK(second.getString("a") == "from first");
    REQUIRE(second.setString("b", "from second"));
    gap();
    CHECK(first.getString("b") == "from second");
    REQUIRE(first.setString("c", "again"));

    UserSettings third(file);
    CHECK(third.getString("a") == "from first");
    CHECK(third.getString("b") == "from second");
    CHECK(third.getString("c") == "again");
}
