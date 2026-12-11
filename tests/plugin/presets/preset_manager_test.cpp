// Shared preset manager (plugins/common/shell/presets/PresetManager.{h,cpp},
// namespace analog::presets).
//
// Requirements and sources (the preset-manager job, 2026-11-23; not a DSP metric, so every check
// is exact or structural):
// 1. Tree: folders with no preset anywhere below them are hidden; the user's example layout.
// 2. Sorting: folders before presets, case-insensitive natural order (p2 < p10).
// 3. Factory + user merge: same-named folders merge; factory nodes refuse remove / overwrite.
// 4. Round trip: every non-excluded parameter restored exactly (stepped: identical normalised
//    value; continuous: |delta normalised| <= 1e-6, float text precision); excluded parameter ids
//    and state keys are neither written nor changed; missing ids go to default; unknown ids are
//    ignored; notes round-trip and notesFor reads them.
// 5. isModified (user rule change, 2026-11-25): true only when the live non-excluded parameter
//    values differ from the values saved in the loaded preset (continuous: tolerance 1e-4 of the
//    range; bool / choice: exact); restoring the values clears it; state keys never count.
// 6. Navigation (user requirement change, 2026-11-24): loadNext / loadPrevious move one step among
//    the presets directly in the current preset's folder, in browser order, wrapping at the ends;
//    parent and sub-folders are never entered. A one-preset folder: nothing happens, no reload.
//    No current preset (none loaded, or deleted / not found after rescan): next loads the first,
//    previous the last preset directly in the root folder; empty root: nothing happens.
//    Host program indexing (flatCount / nodeAtFlatIndex) still covers every folder in display order.
// 7. Robustness: malformed XML, wrong plugin id, empty file, binary junk, missing file -> no crash,
//    load returns false, state unchanged; unicode names load and save normally.
// 8. v2 (2026-11-23): extension ".aspreset"; ".apreset" files are ignored.
// 9. folderTree(): user folders only, empty ones included, no presets; root "Presets" with
//    relativePath ""; folders sorted in natural order.
// 10. setUserFolder: switches and rescans, creates a missing folder, rejects a file path or a
//     folder that cannot be created (state, folder and stored setting unchanged); the choice is
//     stored under "presets.folder.<pluginId>" and a new manager starts in it.
//     All managers use PresetConfig::settings with a temp-file UserSettings.
// 11. State keys (2026-11-23): non-excluded root state properties are saved as
//     <State key=".." value=".."/> and restored; keys missing from a file go to
//     PresetConfig::stateDefaults; excluded keys and x_preset_name are never written or changed;
//     state-key changes never mark the preset modified (see 5).
// 12. Scan limits (2026-11-24): at most maxUserPresets user presets are kept (the scan stops when
//     that many are added) and tooManyPresets is set when more exist; the root folder is level 0,
//     folders down to level maxFolderDepth are entered, deeper ones are not and set tooDeep;
//     folderTree() obeys the same depth; directory symlinks are never entered;
//     takeScanWarnings() returns the flags of every scan since the last call (OR-ed), then clears.
//     Exactly maxUserPresets presets: the warning is not asserted (open question, see report).
// 13. (2026-11-25) Presets directly in the root load normally and saving into the root is allowed;
//     defaultSaveFolder() returns <root>/User and creates it (empty) only when called.
// File format: <AnalogPreset plugin=".." version="1" name=".."><Notes>..</Notes>
//              <Param id=".." value=".."/></AnalogPreset>, real (denormalised) values.
#include "plugin/presets/PresetTestProcessor.h"

#include "PresetManager.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <system_error>
#include <type_traits>
#include <vector>

using analog::presets::PresetConfig;
using analog::presets::PresetManager;
using analog::presets::PresetNode;
using analog::presets::ScanWarnings;
using analog::settings::UserSettings;
using namespace analog_test::presets;

namespace {

const juce::String kPluginId = "dev.analogsim.preset-test";
constexpr double kContinuousTolerance = 1.0e-6;

// The node containers may hold nodes or pointers to nodes; the tests accept either.
template <typename T>
const PresetNode& deref(const T& value)
{
    if constexpr (std::is_same_v<std::remove_cvref_t<T>, PresetNode>)
        return value;
    else
        return *value;
}

template <typename List>
void assignList(List& target, const juce::StringArray& source)
{
    if constexpr (std::is_same_v<List, juce::StringArray>)
        target = source;
    else
        for (const auto& item : source)
            target.push_back(item);
}

class TempFolder
{
public:
    TempFolder()
        : folder(juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getChildFile("analog_preset_test_" + juce::Uuid().toDashedString()))
    {
        folder.createDirectory();
    }
    ~TempFolder() { folder.deleteRecursively(); }
    const juce::File folder;
};

juce::RangedAudioParameter& param(juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    auto* p = apvts.getParameter(id);
    REQUIRE(p != nullptr);
    return *p;
}

void setReal(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float value)
{
    auto& p = param(apvts, id);
    p.setValueNotifyingHost(p.convertTo0to1(value));
}

float real(juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    auto& p = param(apvts, id);
    return p.convertFrom0to1(p.getValue());
}

float defaultReal(juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    auto& p = param(apvts, id);
    return p.convertFrom0to1(p.getDefaultValue());
}

struct StateSnapshot
{
    std::map<juce::String, float> normalised;
    std::map<juce::String, juce::var> properties;
    bool operator==(const StateSnapshot&) const = default;
};

StateSnapshot snapshot(juce::AudioProcessorValueTreeState& apvts)
{
    StateSnapshot s;
    for (auto* p : apvts.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p))
            s.normalised[ranged->getParameterID()] = ranged->getValue();
    for (const auto& key : kExcludedStateKeys)
        s.properties[key] = apvts.state.getProperty(key);
    return s;
}

juce::String presetXml(const juce::String& pluginId, const juce::String& name,
                       const std::vector<std::pair<juce::String, double>>& values,
                       const juce::String& notes = {})
{
    juce::XmlElement root("AnalogPreset");
    root.setAttribute("plugin", pluginId);
    root.setAttribute("version", "1");
    root.setAttribute("name", name);
    root.createNewChildElement("Notes")->addTextElement(notes);
    for (const auto& [id, value] : values)
    {
        auto* p = root.createNewChildElement("Param");
        p->setAttribute("id", id);
        p->setAttribute("value", value);
    }
    return root.toString();
}

juce::File writePreset(const juce::File& userFolder, const juce::String& relativeFolder,
                       const juce::String& name, double gain)
{
    auto folder = relativeFolder.isEmpty() ? userFolder : userFolder.getChildFile(relativeFolder);
    folder.createDirectory();
    auto file = folder.getChildFile(name + ".aspreset");
    REQUIRE(file.replaceWithText(presetXml(kPluginId, name, {{"gain", gain}})));
    return file;
}

std::vector<juce::String> childNames(const PresetNode& node)
{
    std::vector<juce::String> names;
    for (const auto& child : node.children)
        names.push_back(deref(child).name);
    return names;
}

const PresetNode* findChild(const PresetNode& node, const juce::String& name)
{
    for (const auto& child : node.children)
        if (deref(child).name == name)
            return &deref(child);
    return nullptr;
}

const PresetNode* findPath(const PresetNode& root, const juce::StringArray& path)
{
    const PresetNode* node = &root;
    for (const auto& part : path)
    {
        node = findChild(*node, part);
        if (node == nullptr)
            return nullptr;
    }
    return node;
}

const PresetNode& requirePath(const PresetNode& root, const juce::StringArray& path)
{
    const auto* node = findPath(root, path);
    INFO("path: " << path.joinIntoString("/"));
    REQUIRE(node != nullptr);
    return *node;
}

void collectPresetsInDisplayOrder(const PresetNode& node, std::vector<const PresetNode*>& out)
{
    for (const auto& child : node.children)
    {
        const auto& c = deref(child);
        if (c.isFolder)
            collectPresetsInDisplayOrder(c, out);
        else
            out.push_back(&c);
    }
}

struct Rig
{
    explicit Rig(std::vector<std::pair<juce::String, juce::String>> factoryXml = {})
    {
        config.pluginId = kPluginId;
        config.pluginName = "Preset Test";
        config.userFolder = temp.folder;
        config.settings = &settings;
        assignList(config.excludedParameterIds, kExcludedParameterIds);
        assignList(config.excludedStateKeys, kExcludedStateKeys);
        for (const auto& [path, xml] : factoryXml)
            config.factory.push_back({path, juce::MemoryBlock(xml.toRawUTF8(), xml.getNumBytesAsUTF8())});
    }

    PresetManager& make()
    {
        manager = std::make_unique<PresetManager>(processor.apvts, config);
        manager->rescan();
        return *manager;
    }

    juce::ScopedJuceInitialiser_GUI juce;
    TempFolder temp;
    TempFolder settingsTemp;
    // Every manager gets a test settings file; the real per-user settings.json is never used.
    UserSettings settings{settingsTemp.folder.getChildFile("settings.json")};
    PresetTestProcessor processor;
    PresetConfig config;
    std::unique_ptr<PresetManager> manager;
};

void writeUserExample(const juce::File& user)
{
    writePreset(user, "folder1/folder11", "preset101", 1.0);
    writePreset(user, "folder1", "preset11", 2.0);
    writePreset(user, "folder1", "preset12", 3.0);
    writePreset(user, "", "preset01", 4.0);
    writePreset(user, "", "preset02", 5.0);
    REQUIRE(user.getChildFile("folder2").createDirectory());
    REQUIRE(user.getChildFile("folder3/folder31").createDirectory());
}

} // namespace

TEST_CASE("Preset tree hides empty folders and matches the user's example", "[presets_tree]")
{
    Rig rig;
    writeUserExample(rig.temp.folder);
    auto& manager = rig.make();
    const auto& root = manager.root();

    CHECK(childNames(root) == std::vector<juce::String>{"folder1", "preset01", "preset02"});
    CHECK(findChild(root, "folder2") == nullptr);
    CHECK(findChild(root, "folder3") == nullptr);

    const auto& folder1 = requirePath(root, {"folder1"});
    CHECK(folder1.isFolder);
    CHECK(childNames(folder1) == std::vector<juce::String>{"folder11", "preset11", "preset12"});

    const auto& folder11 = requirePath(root, {"folder1", "folder11"});
    CHECK(folder11.isFolder);
    CHECK(childNames(folder11) == std::vector<juce::String>{"preset101"});

    const auto& preset101 = requirePath(root, {"folder1", "folder11", "preset101"});
    CHECK_FALSE(preset101.isFolder);
    CHECK_FALSE(preset101.isFactory);
    CHECK(preset101.children.empty());
    CHECK(preset101.file == rig.temp.folder.getChildFile("folder1/folder11/preset101.aspreset"));

    std::vector<const PresetNode*> flat;
    collectPresetsInDisplayOrder(root, flat);
    REQUIRE(flat.size() == 5);
    for (size_t i = 0; i < flat.size(); ++i)
    {
        INFO("preset " << flat[i]->name);
        CHECK(flat[i]->flatIndex == static_cast<int>(i));
    }

    SECTION("a folder that gains a preset appears after rescan")
    {
        writePreset(rig.temp.folder, "folder2", "late", 0.0);
        manager.rescan();
        CHECK(childNames(manager.root())
              == std::vector<juce::String>{"folder1", "folder2", "preset01", "preset02"});
    }
}

TEST_CASE("The default extension is .aspreset and .apreset files are ignored", "[presets_extension]")
{
    Rig rig;
    CHECK(PresetConfig{}.extension == ".aspreset");
    writePreset(rig.temp.folder, "", "Current", 1.0);
    REQUIRE(rig.temp.folder.getChildFile("Legacy.apreset")
                .replaceWithText(presetXml(kPluginId, "Legacy", {{"gain", 2.0}})));
    REQUIRE(rig.temp.folder.getChildFile("OldOnly/Old.apreset").create().wasOk());
    REQUIRE(rig.temp.folder.getChildFile("OldOnly/Old.apreset")
                .replaceWithText(presetXml(kPluginId, "Old", {{"gain", 2.0}})));

    auto& manager = rig.make();
    CHECK(childNames(manager.root()) == std::vector<juce::String>{"Current"});

    REQUIRE(manager.saveAs("Saved", {}, ""));
    CHECK(rig.temp.folder.getChildFile("Saved.aspreset").existsAsFile());
    CHECK_FALSE(rig.temp.folder.getChildFile("Saved.apreset").exists());
}

TEST_CASE("folderTree lists every user folder, empty ones included, and no presets",
          "[presets_folder_tree]")
{
    Rig rig({{"FactoryOnly/F.aspreset", presetXml(kPluginId, "F", {{"gain", 1.0}})}});
    writeUserExample(rig.temp.folder);
    for (const auto* folder : {"f10", "F9", "alpha"})
        REQUIRE(rig.temp.folder.getChildFile(folder).createDirectory());
    auto& manager = rig.make();

    const auto tree = manager.folderTree();
    CHECK(tree.name == "Presets");
    CHECK(tree.relativePath.isEmpty());
    CHECK(tree.isFolder);
    CHECK(childNames(tree)
          == std::vector<juce::String>{"alpha", "F9", "f10", "folder1", "folder2", "folder3"});

    std::function<void(const PresetNode&)> checkFoldersOnly = [&](const PresetNode& node) {
        for (const auto& child : node.children)
        {
            INFO("node " << child.relativePath);
            CHECK(child.isFolder);
            CHECK_FALSE(child.isFactory);
            checkFoldersOnly(child);
        }
    };
    checkFoldersOnly(tree);

    CHECK(childNames(requirePath(tree, {"folder1"})) == std::vector<juce::String>{"folder11"});
    CHECK(requirePath(tree, {"folder1", "folder11"}).children.empty());
    CHECK(requirePath(tree, {"folder2"}).children.empty());
    CHECK(childNames(requirePath(tree, {"folder3"})) == std::vector<juce::String>{"folder31"});
    CHECK(requirePath(tree, {"folder1", "folder11"}).relativePath.replaceCharacter('\\', '/')
          == "folder1/folder11");

    CHECK(findChild(manager.root(), "folder2") == nullptr);
}

TEST_CASE("setUserFolder switches, creates and rejects folders", "[presets_user_folder]")
{
    Rig rig;
    writePreset(rig.temp.folder, "", "InFirst", 1.0);
    auto& manager = rig.make();
    REQUIRE(manager.load(requirePath(manager.root(), {"InFirst"})));
    const auto before = snapshot(rig.processor.apvts);

    TempFolder second;
    writePreset(second.folder, "Sub", "InSecond", 2.0);
    const juce::String storedKey = "presets.folder." + kPluginId;

    SECTION("an existing folder is used and rescanned")
    {
        REQUIRE(manager.setUserFolder(second.folder));
        CHECK(manager.userFolder() == second.folder);
        CHECK(childNames(manager.root()) == std::vector<juce::String>{"Sub"});
        CHECK(findPath(manager.root(), {"Sub", "InSecond"}) != nullptr);
        CHECK(snapshot(rig.processor.apvts) == before);
        CHECK(rig.settings.getString(storedKey) == second.folder.getFullPathName());

        auto config = rig.config;
        config.userFolder = rig.temp.folder;
        PresetManager restarted(rig.processor.apvts, config);
        restarted.rescan();
        CHECK(restarted.userFolder() == second.folder);
        CHECK(findPath(restarted.root(), {"Sub", "InSecond"}) != nullptr);
        CHECK(UserSettings(rig.settings.file()).getString(storedKey)
              == second.folder.getFullPathName());
    }

    SECTION("a missing folder is created")
    {
        const auto fresh = second.folder.getChildFile("new/deeper");
        REQUIRE_FALSE(fresh.exists());
        REQUIRE(manager.setUserFolder(fresh));
        CHECK(fresh.isDirectory());
        CHECK(manager.userFolder() == fresh);
        CHECK(manager.root().children.empty());
        REQUIRE(manager.saveAs("There", {}, ""));
        CHECK(fresh.getChildFile("There.aspreset").existsAsFile());
        CHECK(rig.settings.getString(storedKey) == fresh.getFullPathName());
    }

    SECTION("a file path or an uncreatable folder is rejected")
    {
        const auto aFile = second.folder.getChildFile("Sub/InSecond.aspreset");
        REQUIRE(aFile.existsAsFile());
        CHECK_FALSE(manager.setUserFolder(aFile));
        CHECK_FALSE(manager.setUserFolder(aFile.getChildFile("below-a-file")));
        CHECK(manager.userFolder() == rig.temp.folder);
        CHECK(findPath(manager.root(), {"InFirst"}) != nullptr);
        CHECK(manager.currentName() == "InFirst");
        CHECK(snapshot(rig.processor.apvts) == before);
        CHECK(rig.settings.getString(storedKey, "unset") == "unset");
    }
}

// D-064 and naming inventory section 4: with no stored choice the default folder is created
// silently; a user-chosen folder that has gone missing is never re-created and saving is refused.
TEST_CASE("A missing chosen preset folder is not re-created; the default folder is",
          "[presets_missing_folder]")
{
    Rig rig;
    const auto defaultFolder = rig.temp.folder.getChildFile("Vendor/Product/Presets");
    rig.config.userFolder = defaultFolder;
    const juce::String storedKey = "presets.folder." + kPluginId;

    SECTION("no stored choice: the default folder is created")
    {
        REQUIRE_FALSE(defaultFolder.exists());
        auto& manager = rig.make();
        CHECK(defaultFolder.isDirectory());
        CHECK(manager.userFolder() == defaultFolder);
        CHECK_FALSE(manager.userFolderMissing());
        CHECK(rig.settings.getString(storedKey, "unset") == "unset");
    }

    SECTION("a chosen folder deleted between sessions stays missing")
    {
        TempFolder chooser;
        const auto chosen = chooser.folder.getChildFile("Chosen");
        {
            auto& first = rig.make();
            REQUIRE(first.setUserFolder(chosen));
            REQUIRE(chosen.isDirectory());
            rig.manager.reset();
        }
        REQUIRE(chosen.deleteRecursively());
        REQUIRE(defaultFolder.deleteRecursively());

        auto& manager = rig.make();
        CHECK(manager.userFolder() == chosen);
        CHECK(manager.userFolderMissing());
        CHECK_FALSE(chosen.exists());
        manager.rescan();
        CHECK(manager.defaultSaveFolder() == juce::File());
        CHECK_FALSE(manager.saveAs("Refused", {}, ""));
        CHECK_FALSE(manager.saveAs("Refused", {}, "Sub"));
        CHECK(manager.folderTree().children.empty());
        CHECK_FALSE(chosen.exists());
        CHECK_FALSE(defaultFolder.exists());
        CHECK(rig.settings.getString(storedKey) == chosen.getFullPathName());
    }

    SECTION("a chosen folder deleted while running: Save As is refused")
    {
        TempFolder chooser;
        const auto chosen = chooser.folder.getChildFile("Chosen");
        auto& manager = rig.make();
        REQUIRE(manager.setUserFolder(chosen));
        REQUIRE(manager.saveAs("Before", {}, ""));
        REQUIRE(chosen.deleteRecursively());

        CHECK(manager.userFolderMissing());
        CHECK_FALSE(manager.saveAs("After", {}, ""));
        CHECK_FALSE(manager.saveAs("After", {}, "Sub"));
        CHECK(manager.defaultSaveFolder() == juce::File());
        manager.rescan();
        CHECK_FALSE(manager.saveAs("After", {}, ""));
        CHECK_FALSE(chosen.exists());
        CHECK(manager.userFolder() == chosen);
    }

    SECTION("a chosen folder deleted while running: overwriting the current preset is refused")
    {
        TempFolder chooser;
        const auto chosen = chooser.folder.getChildFile("Chosen");
        auto& manager = rig.make();
        REQUIRE(manager.setUserFolder(chosen));
        REQUIRE(manager.saveAs("Before", {}, ""));
        REQUIRE(chosen.deleteRecursively());

        // No rescan yet: the current preset still points into the deleted folder.
        CHECK(manager.userFolderMissing());
        CHECK_FALSE(manager.overwriteCurrent());
        CHECK_FALSE(chosen.exists());
    }
}

TEST_CASE("defaultSaveFolder is <root>/User, created empty only when asked; the root still works",
          "[presets_user_folder]")
{
    Rig rig;
    writePreset(rig.temp.folder, "", "InRoot", 2.0);
    const auto userSub = rig.temp.folder.getChildFile("User");
    auto& manager = rig.make();
    CHECK_FALSE(userSub.exists()); // not created by construction or scan

    CHECK(manager.defaultSaveFolder() == userSub);
    CHECK(userSub.isDirectory());
    CHECK(userSub.getNumberOfChildFiles(juce::File::findFilesAndDirectories) == 0);

    REQUIRE(manager.load(requirePath(manager.root(), {"InRoot"})));
    CHECK(real(rig.processor.apvts, "gain") == 2.0f);
    setReal(rig.processor.apvts, "gain", -3.0f);
    REQUIRE(manager.saveAs("SavedInRoot", {}, ""));
    CHECK(rig.temp.folder.getChildFile("SavedInRoot.aspreset").existsAsFile());
    CHECK(manager.currentName() == "SavedInRoot");
    setReal(rig.processor.apvts, "gain", 0.0f);
    REQUIRE(manager.load(requirePath(manager.root(), {"SavedInRoot"})));
    CHECK(real(rig.processor.apvts, "gain") == -3.0f);
    CHECK(userSub.getNumberOfChildFiles(juce::File::findFilesAndDirectories) == 0);
}

TEST_CASE("Non-excluded state keys round-trip, default when missing, and never set isModified",
          "[presets_state]")
{
    Rig rig;
    rig.config.stateDefaults = {{"x_trim_link", juce::var(false)}, {"x_extra", juce::var("dflt")}};
    auto& tree = rig.processor.apvts.state;
    tree.setProperty("x_trim_link", true, nullptr);
    tree.setProperty("x_extra", "custom text", nullptr);
    auto& manager = rig.make();

    REQUIRE(manager.saveAs("WithState", {}, ""));
    const auto file = rig.temp.folder.getChildFile("WithState.aspreset");
    REQUIRE(file.existsAsFile());

    SECTION("the file holds non-excluded keys only")
    {
        auto xml = juce::parseXML(file);
        REQUIRE(xml != nullptr);
        std::map<juce::String, juce::String> written;
        for (auto* e : xml->getChildWithTagNameIterator("State"))
            written[e->getStringAttribute("key")] = e->getStringAttribute("value");
        CHECK(written.size() == 2);
        CHECK(written["x_trim_link"] == "1");
        CHECK(written["x_extra"] == "custom text");
        for (const auto* key : {"uiScale", "trimLink", PresetManager::presetNameKey})
        {
            INFO("key " << key);
            CHECK(written.count(key) == 0);
        }
    }

    SECTION("load restores non-excluded keys and leaves excluded ones")
    {
        tree.setProperty("x_trim_link", false, nullptr);
        tree.setProperty("x_extra", "changed", nullptr);
        tree.setProperty("uiScale", 2.0, nullptr);
        tree.setProperty("trimLink", true, nullptr);
        manager.rescan();
        REQUIRE(manager.load(requirePath(manager.root(), {"WithState"})));
        CHECK(static_cast<bool>(tree.getProperty("x_trim_link")));
        CHECK(tree.getProperty("x_extra").toString() == "custom text");
        CHECK(static_cast<double>(tree.getProperty("uiScale")) == 2.0);
        CHECK(static_cast<bool>(tree.getProperty("trimLink")));
        CHECK(manager.currentName() == "WithState");
    }

    SECTION("keys missing from a file go to stateDefaults; excluded keys in a file are ignored")
    {
        auto root = juce::parseXML(presetXml(kPluginId, "NoState", {{"gain", 1.0}}));
        REQUIRE(root != nullptr);
        for (const auto& [key, value] : std::vector<std::pair<juce::String, juce::String>>{
                 {"uiScale", "9"}, {"trimLink", "1"}, {PresetManager::presetNameKey, "Hijack"}})
        {
            auto* e = root->createNewChildElement("State");
            e->setAttribute("key", key);
            e->setAttribute("value", value);
        }
        REQUIRE(rig.temp.folder.getChildFile("NoState.aspreset").replaceWithText(root->toString()));
        tree.setProperty("uiScale", 1.5, nullptr);
        tree.setProperty("trimLink", false, nullptr);
        manager.rescan();
        REQUIRE(manager.load(requirePath(manager.root(), {"NoState"})));
        CHECK_FALSE(static_cast<bool>(tree.getProperty("x_trim_link")));
        CHECK(tree.getProperty("x_extra").toString() == "dflt");
        CHECK(static_cast<double>(tree.getProperty("uiScale")) == 1.5);
        CHECK_FALSE(static_cast<bool>(tree.getProperty("trimLink")));
        CHECK(manager.currentName() == "NoState");
        CHECK_FALSE(manager.isModified());
    }

    SECTION("a bad file leaves state keys unchanged")
    {
        REQUIRE(rig.temp.folder.getChildFile("Bad.aspreset").replaceWithText("<AnalogPreset"));
        tree.setProperty("x_extra", "before bad", nullptr);
        PresetNode bad;
        bad.name = "Bad";
        bad.relativePath = "Bad.aspreset";
        bad.file = rig.temp.folder.getChildFile("Bad.aspreset");
        CHECK_FALSE(manager.load(bad));
        CHECK(static_cast<bool>(tree.getProperty("x_trim_link")));
        CHECK(tree.getProperty("x_extra").toString() == "before bad");
    }

    SECTION("state-key changes never mark it modified; only parameter values do")
    {
        manager.rescan();
        REQUIRE(manager.load(requirePath(manager.root(), {"WithState"})));
        CHECK_FALSE(manager.isModified());
        tree.setProperty("uiScale", 3.0, nullptr);
        tree.setProperty("trimLink", false, nullptr);
        CHECK_FALSE(manager.isModified());
        tree.setProperty(PresetManager::presetNameKey, "Renamed elsewhere", nullptr);
        CHECK_FALSE(manager.isModified());
        tree.setProperty("x_trim_link", false, nullptr);
        CHECK_FALSE(manager.isModified());
        tree.setProperty("x_extra", "edited", nullptr);
        CHECK_FALSE(manager.isModified());
        setReal(rig.processor.apvts, "gain", 6.0f);
        CHECK(manager.isModified());
        REQUIRE(manager.overwriteCurrent());
        CHECK_FALSE(manager.isModified());
    }
}

TEST_CASE("Preset tree sorts folders first, case-insensitive natural order", "[presets_sorting]")
{
    Rig rig;
    const auto& user = rig.temp.folder;
    for (const auto* name : {"p10", "p2", "P1", "beta", "Alpha", "gamma"})
        writePreset(user, "", name, 0.0);
    for (const auto* folder : {"zeta", "Eta", "f10", "f9"})
        writePreset(user, folder, "inside", 0.0);

    auto& manager = rig.make();
    CHECK(childNames(manager.root())
          == std::vector<juce::String>{"Eta", "f9", "f10", "zeta", "Alpha", "beta", "gamma", "P1",
                                       "p2", "p10"});
}

TEST_CASE("Factory and user presets merge; factory nodes are read-only", "[presets_factory]")
{
    Rig rig({{"Drums/Kick.aspreset", presetXml(kPluginId, "Kick", {{"gain", 6.0}})},
             {"Init.aspreset", presetXml(kPluginId, "Init", {{"gain", 0.0}})}});
    writePreset(rig.temp.folder, "Drums", "Snare", -3.0);
    writePreset(rig.temp.folder, "", "Mine", 2.0);
    auto& manager = rig.make();
    const auto& root = manager.root();

    CHECK(childNames(root) == std::vector<juce::String>{"Drums", "Init", "Mine"});
    const auto& drums = requirePath(root, {"Drums"});
    CHECK(childNames(drums) == std::vector<juce::String>{"Kick", "Snare"});
    CHECK(requirePath(root, {"Drums", "Kick"}).isFactory);
    CHECK_FALSE(requirePath(root, {"Drums", "Snare"}).isFactory);
    CHECK(requirePath(root, {"Init"}).isFactory);
    CHECK_FALSE(requirePath(root, {"Mine"}).isFactory);

    SECTION("remove refuses a factory preset")
    {
        CHECK_FALSE(manager.remove(requirePath(manager.root(), {"Drums", "Kick"})));
        manager.rescan();
        CHECK(findPath(manager.root(), {"Drums", "Kick"}) != nullptr);
    }

    SECTION("overwriteCurrent refuses a factory preset")
    {
        REQUIRE(manager.load(requirePath(manager.root(), {"Drums", "Kick"})));
        CHECK(real(rig.processor.apvts, "gain") == 6.0f);
        setReal(rig.processor.apvts, "gain", -12.0f);
        CHECK_FALSE(manager.overwriteCurrent());
        manager.rescan();
        REQUIRE(manager.load(requirePath(manager.root(), {"Drums", "Kick"})));
        CHECK(real(rig.processor.apvts, "gain") == 6.0f);
    }

    SECTION("remove deletes a user preset")
    {
        const auto snareFile = rig.temp.folder.getChildFile("Drums/Snare.aspreset");
        REQUIRE(snareFile.existsAsFile());
        CHECK(manager.remove(requirePath(manager.root(), {"Drums", "Snare"})));
        manager.rescan();
        CHECK_FALSE(snareFile.existsAsFile());
        CHECK(findPath(manager.root(), {"Drums", "Snare"}) == nullptr);
        CHECK(findPath(manager.root(), {"Drums", "Kick"}) != nullptr);
    }
}

TEST_CASE("Save then load restores parameters; exclusions are respected", "[presets_round_trip]")
{
    Rig rig;
    auto& apvts = rig.processor.apvts;
    auto& manager = rig.make();
    const juce::String notes = juce::String(juce::CharPointer_UTF8(
        "Line one\nLine two with <tags> & \"quotes\" \xc3\xa9\xe6\x97\xa5"));

    setReal(apvts, "gain", 7.3f);
    setReal(apvts, "freq", 3456.7f);
    setReal(apvts, "mode", 3.0f);
    setReal(apvts, "on", 0.0f);
    setReal(apvts, "steps", 8.0f);
    setReal(apvts, "x_quality", 4.0f);
    setReal(apvts, "x_os_phase", 1.0f);
    apvts.state.setProperty("uiScale", 1.5, nullptr);
    apvts.state.setProperty("trimLink", true, nullptr);
    const auto saved = snapshot(apvts);

    REQUIRE(manager.saveAs("RoundTrip", notes, ""));
    CHECK_FALSE(manager.isModified());
    CHECK(manager.currentName() == "RoundTrip");

    const auto file = rig.temp.folder.getChildFile("RoundTrip.aspreset");
    REQUIRE(file.existsAsFile());

    SECTION("the file has the documented format, real values and no excluded items")
    {
        const auto text = file.loadFileAsString();
        for (const auto& key : kExcludedStateKeys)
            CHECK_FALSE(text.contains(key));
        auto xml = juce::parseXML(file);
        REQUIRE(xml != nullptr);
        CHECK(xml->hasTagName("AnalogPreset"));
        CHECK(xml->getStringAttribute("plugin") == kPluginId);
        CHECK(xml->getStringAttribute("version") == "1");
        CHECK(xml->getStringAttribute("name") == "RoundTrip");
        auto* notesElement = xml->getChildByName("Notes");
        REQUIRE(notesElement != nullptr);
        CHECK(notesElement->getAllSubText() == notes);

        juce::StringArray written;
        for (auto* p : xml->getChildWithTagNameIterator("Param"))
        {
            const auto id = p->getStringAttribute("id");
            written.add(id);
            INFO("param " << id);
            CHECK(std::abs(p->getDoubleAttribute("value") - real(apvts, id)) <= 1.0e-3);
        }
        written.sort(false);
        auto expected = kSavedParameterIds;
        expected.sort(false);
        CHECK(written == expected);
    }

    SECTION("load restores every saved parameter and leaves exclusions alone")
    {
        setReal(apvts, "gain", -5.0f);
        setReal(apvts, "freq", 100.0f);
        setReal(apvts, "mode", 0.0f);
        setReal(apvts, "on", 1.0f);
        setReal(apvts, "steps", 1.0f);
        setReal(apvts, "x_quality", 0.0f);
        setReal(apvts, "x_os_phase", 0.0f);
        apvts.state.setProperty("uiScale", 2.0, nullptr);
        apvts.state.setProperty("trimLink", false, nullptr);
        const auto excludedBefore = snapshot(apvts);

        manager.rescan();
        const auto& node = requirePath(manager.root(), {"RoundTrip"});
        REQUIRE(manager.load(node));
        const auto restored = snapshot(apvts);

        for (const auto& id : kSavedParameterIds)
        {
            INFO("param " << id);
            if (id == "freq")
                CHECK(std::abs(restored.normalised.at(id) - saved.normalised.at(id))
                      <= kContinuousTolerance);
            else
                CHECK(restored.normalised.at(id) == saved.normalised.at(id));
        }
        for (const auto& id : kExcludedParameterIds)
        {
            INFO("excluded param " << id);
            CHECK(restored.normalised.at(id) == excludedBefore.normalised.at(id));
        }
        CHECK(restored.properties == excludedBefore.properties);
        CHECK(manager.notesFor(requirePath(manager.root(), {"RoundTrip"})) == notes);
    }

    SECTION("saveAs into a relative folder creates it")
    {
        REQUIRE(manager.saveAs("Deep", {}, "Sub/Deeper"));
        CHECK(rig.temp.folder.getChildFile("Sub/Deeper/Deep.aspreset").existsAsFile());
        manager.rescan();
        CHECK(findPath(manager.root(), {"Sub", "Deeper", "Deep"}) != nullptr);
    }
}

TEST_CASE("Missing parameters go to default, unknown ids are ignored", "[presets_round_trip]")
{
    Rig rig;
    auto& apvts = rig.processor.apvts;
    const auto file = rig.temp.folder.getChildFile("Partial.aspreset");
    REQUIRE(file.replaceWithText(
        presetXml(kPluginId, "Partial", {{"gain", 5.0}, {"bogus", 3.0}, {"x_quality", 3.0}})));
    auto& manager = rig.make();

    setReal(apvts, "gain", -20.0f);
    setReal(apvts, "freq", 50.0f);
    setReal(apvts, "mode", 3.0f);
    setReal(apvts, "on", 0.0f);
    setReal(apvts, "steps", 9.0f);
    setReal(apvts, "x_quality", 2.0f);
    apvts.state.setProperty("uiScale", 1.25, nullptr);

    REQUIRE(manager.load(requirePath(manager.root(), {"Partial"})));
    CHECK(real(apvts, "gain") == 5.0f);
    for (const auto* id : {"freq", "mode", "on", "steps"})
    {
        INFO("param " << id);
        CHECK(real(apvts, id) == defaultReal(apvts, id));
    }
    CHECK(real(apvts, "x_quality") == 2.0f);
    CHECK(static_cast<double>(apvts.state.getProperty("uiScale")) == 1.25);
    CHECK(apvts.getParameter("bogus") == nullptr);
}

TEST_CASE("isModified tracks only non-excluded changes", "[presets_modified]")
{
    Rig rig;
    auto& apvts = rig.processor.apvts;
    writePreset(rig.temp.folder, "", "Base", 1.0);
    auto& manager = rig.make();

    REQUIRE(manager.load(requirePath(manager.root(), {"Base"})));
    CHECK_FALSE(manager.isModified());

    SECTION("a non-excluded change marks it modified; load and save clear it")
    {
        setReal(apvts, "gain", 4.0f);
        CHECK(manager.isModified());
        REQUIRE(manager.load(requirePath(manager.root(), {"Base"})));
        CHECK_FALSE(manager.isModified());
        setReal(apvts, "mode", 2.0f);
        CHECK(manager.isModified());
        REQUIRE(manager.saveAs("Second", {}, ""));
        CHECK_FALSE(manager.isModified());
        setReal(apvts, "steps", 7.0f);
        CHECK(manager.isModified());
        REQUIRE(manager.overwriteCurrent());
        CHECK_FALSE(manager.isModified());
    }

    SECTION("restoring the saved values clears it; tolerance 1e-4 of range, bool and choice exact")
    {
        setReal(apvts, "gain", 4.0f);
        CHECK(manager.isModified());
        setReal(apvts, "gain", 1.0f); // Base's value
        CHECK_FALSE(manager.isModified());

        setReal(apvts, "freq", 1001.0f); // 1 Hz < 1e-4 x 19980 Hz
        CHECK_FALSE(manager.isModified());
        setReal(apvts, "freq", 1010.0f);
        CHECK(manager.isModified());
        setReal(apvts, "freq", 1000.0f);
        CHECK_FALSE(manager.isModified());

        setReal(apvts, "on", 0.0f);
        CHECK(manager.isModified());
        setReal(apvts, "on", 1.0f);
        CHECK_FALSE(manager.isModified());
        setReal(apvts, "mode", 2.0f);
        CHECK(manager.isModified());
        setReal(apvts, "mode", 1.0f);
        CHECK_FALSE(manager.isModified());
    }

    SECTION("excluded parameters and state keys do not mark it modified")
    {
        setReal(apvts, "x_quality", 4.0f);
        setReal(apvts, "x_os_phase", 1.0f);
        apvts.state.setProperty("uiScale", 1.75, nullptr);
        apvts.state.setProperty("trimLink", true, nullptr);
        CHECK_FALSE(manager.isModified());
    }
}

namespace {

// Root: folders Bass (A1..A3, sub-folder Deep with D1, D2) and Solo (S1); presets R1..R3.
void writeNavigationLayout(const juce::File& user)
{
    writePreset(user, "Bass/Deep", "D1", 11.0);
    writePreset(user, "Bass/Deep", "D2", 12.0);
    writePreset(user, "Bass", "A1", 1.0);
    writePreset(user, "Bass", "A2", 2.0);
    writePreset(user, "Bass", "A3", 3.0);
    writePreset(user, "Solo", "S1", 7.0);
    writePreset(user, "", "R1", 4.0);
    writePreset(user, "", "R2", 5.0);
    writePreset(user, "", "R3", 6.0);
}

using NamedGains = std::vector<std::pair<juce::String, float>>;

// Starts on order[0]; two full laps forward, then two backward.
void checkRotation(PresetManager& manager, juce::AudioProcessorValueTreeState& apvts,
                   const NamedGains& order)
{
    const auto count = order.size();
    for (size_t step = 1; step <= 2 * count; ++step)
    {
        const auto& [name, gain] = order[step % count];
        INFO("next step " << step);
        manager.loadNext();
        CHECK(manager.currentName() == name);
        CHECK(real(apvts, "gain") == gain);
    }
    for (size_t step = 1; step <= 2 * count; ++step)
    {
        const auto& [name, gain] = order[(2 * count - step) % count];
        INFO("previous step " << step);
        manager.loadPrevious();
        CHECK(manager.currentName() == name);
        CHECK(real(apvts, "gain") == gain);
    }
}

std::vector<juce::String> flatPaths(const PresetManager& manager)
{
    std::vector<juce::String> paths;
    for (int i = 0; i < manager.flatCount(); ++i)
    {
        const auto* node = manager.nodeAtFlatIndex(i);
        REQUIRE(node != nullptr);
        paths.push_back(node->relativePath);
    }
    return paths;
}

void checkLoadsRootEnd(Rig& rig, bool next)
{
    auto& manager = *rig.manager;
    if (next)
        manager.loadNext();
    else
        manager.loadPrevious();
    CHECK(manager.currentName() == (next ? "R1" : "R3"));
    CHECK(real(rig.processor.apvts, "gain") == (next ? 4.0f : 6.0f));
}

} // namespace

TEST_CASE("loadNext and loadPrevious rotate only among the current folder's own presets",
          "[presets_navigation]")
{
    Rig rig;
    writeNavigationLayout(rig.temp.folder);
    auto& manager = rig.make();
    auto& apvts = rig.processor.apvts;

    SECTION("a folder with a sub-folder rotates and wraps both ways, never leaving it")
    {
        REQUIRE(manager.load(requirePath(manager.root(), {"Bass", "A1"})));
        checkRotation(manager, apvts, {{"A1", 1.0f}, {"A2", 2.0f}, {"A3", 3.0f}});
    }

    SECTION("a sub-folder rotates inside itself, never entering its parent")
    {
        REQUIRE(manager.load(requirePath(manager.root(), {"Bass", "Deep", "D1"})));
        checkRotation(manager, apvts, {{"D1", 11.0f}, {"D2", 12.0f}});
    }

    SECTION("the root rotates over its own presets, never entering sub-folders")
    {
        REQUIRE(manager.load(requirePath(manager.root(), {"R1"})));
        checkRotation(manager, apvts, {{"R1", 4.0f}, {"R2", 5.0f}, {"R3", 6.0f}});
    }

    SECTION("from the middle of a folder, one step reaches each neighbour")
    {
        REQUIRE(manager.load(requirePath(manager.root(), {"Bass", "A2"})));
        manager.loadNext();
        CHECK(manager.currentName() == "A3");
        REQUIRE(manager.load(requirePath(manager.root(), {"Bass", "A2"})));
        manager.loadPrevious();
        CHECK(manager.currentName() == "A1");
    }
}

TEST_CASE("A one-preset folder: next and previous do nothing and do not reload",
          "[presets_navigation]")
{
    Rig rig;
    writeNavigationLayout(rig.temp.folder);
    auto& manager = rig.make();
    auto& apvts = rig.processor.apvts;

    REQUIRE(manager.load(requirePath(manager.root(), {"Solo", "S1"})));
    REQUIRE(real(apvts, "gain") == 7.0f);
    // A reload would put gain back to 7 and clear the modified flag.
    setReal(apvts, "gain", -9.0f);
    REQUIRE(manager.isModified());
    const auto before = snapshot(apvts);

    manager.loadNext();
    CHECK(manager.currentName() == "S1");
    CHECK(real(apvts, "gain") == -9.0f);
    CHECK(manager.isModified());
    CHECK(snapshot(apvts) == before);

    manager.loadPrevious();
    CHECK(manager.currentName() == "S1");
    CHECK(real(apvts, "gain") == -9.0f);
    CHECK(manager.isModified());
    CHECK(snapshot(apvts) == before);
}

TEST_CASE("No current preset: next loads the first, previous the last root preset",
          "[presets_navigation]")
{
    Rig rig;
    writeNavigationLayout(rig.temp.folder);
    rig.make();
    REQUIRE(rig.manager->currentName().isEmpty());

    SECTION("next") { checkLoadsRootEnd(rig, true); }
    SECTION("previous") { checkLoadsRootEnd(rig, false); }
}

TEST_CASE("An empty root folder: next and previous do nothing", "[presets_navigation]")
{
    Rig rig;
    SECTION("no presets anywhere") {}
    SECTION("presets only in sub-folders")
    {
        writePreset(rig.temp.folder, "Bass", "A1", 1.0);
        writePreset(rig.temp.folder, "Bass/Deep", "D1", 11.0);
    }
    auto& manager = rig.make();
    auto& apvts = rig.processor.apvts;
    setReal(apvts, "gain", -3.0f);
    const auto before = snapshot(apvts);

    manager.loadNext();
    manager.loadPrevious();
    CHECK(manager.currentName().isEmpty());
    CHECK(snapshot(apvts) == before);
}

TEST_CASE("A deleted current preset behaves like no current preset", "[presets_navigation]")
{
    Rig rig;
    writeNavigationLayout(rig.temp.folder);
    bool sameNameElsewhere = false;
    bool deleteOnDisk = false;
    bool next = true;

    SECTION("removed by the manager, next") {}
    SECTION("removed by the manager, previous") { next = false; }
    SECTION("deleted on disk, not found after rescan") { deleteOnDisk = true; }
    SECTION("deleted on disk while another folder has a preset with the same name")
    {
        deleteOnDisk = true;
        sameNameElsewhere = true;
    }

    if (sameNameElsewhere)
        writePreset(rig.temp.folder, "Solo", "A2", 8.0);
    auto& manager = rig.make();
    REQUIRE(manager.load(requirePath(manager.root(), {"Bass", "A2"})));
    if (deleteOnDisk)
    {
        REQUIRE(rig.temp.folder.getChildFile("Bass/A2.aspreset").deleteFile());
        manager.rescan();
    }
    else
    {
        REQUIRE(manager.remove(requirePath(manager.root(), {"Bass", "A2"})));
    }
    checkLoadsRootEnd(rig, next);
}

TEST_CASE("Host program indexing still covers every folder in display order",
          "[presets_navigation]")
{
    Rig rig;
    writeNavigationLayout(rig.temp.folder);
    auto& manager = rig.make();

    const std::vector<juce::String> expected{"Bass/Deep/D1.aspreset", "Bass/Deep/D2.aspreset",
                                             "Bass/A1.aspreset",      "Bass/A2.aspreset",
                                             "Bass/A3.aspreset",      "Solo/S1.aspreset",
                                             "R1.aspreset",           "R2.aspreset",
                                             "R3.aspreset"};
    std::vector<const PresetNode*> display;
    collectPresetsInDisplayOrder(manager.root(), display);
    std::vector<juce::String> displayPaths;
    for (const auto* node : display)
        displayPaths.push_back(node->relativePath);

    CHECK(displayPaths == expected);
    CHECK(manager.flatCount() == 9);
    CHECK(flatPaths(manager) == expected);
    CHECK(manager.nodeAtFlatIndex(9) == nullptr);
    CHECK(manager.nodeAtFlatIndex(-1) == nullptr);

    REQUIRE(manager.load(requirePath(manager.root(), {"Bass", "A1"})));
    manager.loadNext();
    manager.loadPrevious();
    CHECK(manager.flatCount() == 9);
    CHECK(flatPaths(manager) == expected);
}

TEST_CASE("Bad files never crash, load returns false and state is unchanged", "[presets_robustness]")
{
    Rig rig;
    auto& apvts = rig.processor.apvts;
    const auto& user = rig.temp.folder;
    writePreset(user, "", "Good", 3.0);

    REQUIRE(user.getChildFile("Malformed.aspreset")
                .replaceWithText("<AnalogPreset plugin=\"" + kPluginId
                                 + "\" version=\"1\" name=\"Malformed\"><Param id=\"gain\" val"));
    REQUIRE(user.getChildFile("WrongPlugin.aspreset")
                .replaceWithText(presetXml("dev.other.plugin", "WrongPlugin", {{"gain", -9.0}})));
    REQUIRE(user.getChildFile("WrongRoot.aspreset")
                .replaceWithText("<SomethingElse plugin=\"" + kPluginId
                                 + "\"><Param id=\"gain\" value=\"-9\"/></SomethingElse>"));
    REQUIRE(user.getChildFile("Empty.aspreset").create().wasOk());
    {
        std::mt19937 rng(Catch::getSeed());
        juce::MemoryBlock junk(4096);
        for (size_t i = 0; i < junk.getSize(); ++i)
            junk[i] = static_cast<char>(rng() & 0xff);
        REQUIRE(user.getChildFile("Junk.aspreset").replaceWithData(junk.getData(), junk.getSize()));
    }
    const auto unicodeName = juce::String(juce::CharPointer_UTF8(
        "\xc3\x9c" "n" "\xc3\xaf" "c" "\xc3\xb8" "d" "\xc3\xa9"
        " \xe6\x97\xa5\xe6\x9c\xac \xd8\xb3\xd9\x84\xd8\xa7\xd9\x85"));
    const auto unicodeFolder = juce::String(juce::CharPointer_UTF8("\xd9\xbe\xd9\x88\xd8\xb4\xd9\x87"));
    writePreset(user, unicodeFolder, unicodeName, 7.0);
    REQUIRE(user.getChildFile(unicodeFolder + "/Broken " + unicodeName + ".aspreset")
                .replaceWithText("<<<not xml"));

    auto& manager = rig.make();
    REQUIRE(manager.load(requirePath(manager.root(), {"Good"})));
    setReal(apvts, "x_quality", 3.0f);
    const auto before = snapshot(apvts);
    const auto nameBefore = manager.currentName();
    const bool modifiedBefore = manager.isModified();

    const auto bad = [&](const juce::String& relativeFolder, const juce::String& name) {
        const auto file = (relativeFolder.isEmpty() ? user : user.getChildFile(relativeFolder))
                              .getChildFile(name + ".aspreset");
        INFO("bad preset " << name);
        // A manager may hide unreadable files at scan time; the node is then built by hand.
        if (const auto* listed = findPath(manager.root(),
                                          relativeFolder.isEmpty()
                                              ? juce::StringArray{name}
                                              : juce::StringArray{relativeFolder, name}))
        {
            CHECK_FALSE(manager.load(*listed));
        }
        else
        {
            PresetNode node;
            node.name = name;
            node.relativePath = file.getRelativePathFrom(user);
            node.isFolder = false;
            node.isFactory = false;
            node.file = file;
            CHECK_FALSE(manager.load(node));
        }
        CHECK(snapshot(apvts) == before);
        CHECK(manager.currentName() == nameBefore);
        CHECK(manager.isModified() == modifiedBefore);
    };

    bad("", "Malformed");
    bad("", "WrongPlugin");
    bad("", "WrongRoot");
    bad("", "Empty");
    bad("", "Junk");
    bad(unicodeFolder, "Broken " + unicodeName);
    bad("", "DoesNotExist");

    SECTION("a unicode-named preset in a unicode folder loads")
    {
        REQUIRE(manager.load(requirePath(manager.root(), {unicodeFolder, unicodeName})));
        CHECK(manager.currentName() == unicodeName);
        CHECK(real(apvts, "gain") == 7.0f);
    }

    SECTION("a unicode name saves and loads back")
    {
        setReal(apvts, "gain", -2.5f);
        REQUIRE(manager.saveAs(unicodeName + " 2", {}, unicodeFolder));
        CHECK(user.getChildFile(unicodeFolder + "/" + unicodeName + " 2.aspreset").existsAsFile());
        setReal(apvts, "gain", 0.0f);
        manager.rescan();
        REQUIRE(manager.load(requirePath(manager.root(), {unicodeFolder, unicodeName + " 2"})));
        CHECK(real(apvts, "gain") == -2.5f);
    }
}

namespace {

constexpr int kMaxPresets = PresetManager::maxUserPresets;
constexpr int kMaxDepth = PresetManager::maxFolderDepth;

// Relative folder whose level is `level` (root = level 0): "d1/d2/.../d<level>".
juce::String folderAtLevel(int level, const juce::String& stem = "d")
{
    juce::StringArray parts;
    for (int i = 1; i <= level; ++i)
        parts.add(stem + juce::String(i));
    return parts.joinIntoString("/");
}

juce::StringArray pathParts(const juce::String& relativePath)
{
    return juce::StringArray::fromTokens(relativePath, "/", "");
}

void writePresets(const juce::File& user, const juce::String& relativeFolder,
                  const juce::String& prefix, int count)
{
    for (int i = 0; i < count; ++i)
        writePreset(user, relativeFolder, prefix + juce::String(i).paddedLeft('0', 5), 0.0);
}

std::vector<const PresetNode*> allPresets(const PresetNode& root)
{
    std::vector<const PresetNode*> presets;
    collectPresetsInDisplayOrder(root, presets);
    return presets;
}

int countNamed(const PresetNode& root, const juce::String& name)
{
    int count = 0;
    for (const auto* preset : allPresets(root))
        count += preset->name == name ? 1 : 0;
    return count;
}

int deepestFolderLevel(const PresetNode& node, int level = 0)
{
    int deepest = level;
    for (const auto& child : node.children)
        if (child.isFolder)
            deepest = std::max(deepest, deepestFolderLevel(child, level + 1));
    return deepest;
}

bool noWarnings(const ScanWarnings& w)
{
    return !w.tooManyPresets && !w.tooDeep && !w.any();
}

std::filesystem::path nativePath(const juce::File& file)
{
    return std::filesystem::path(file.getFullPathName().toWideCharPointer());
}

} // namespace

TEST_CASE("Scan keeps every preset below the preset limit", "[presets_scan_limits]")
{
    Rig rig;
    const int total = kMaxPresets - 1;
    writePresets(rig.temp.folder, "", "root", total / 2);
    writePresets(rig.temp.folder, "Sub", "sub", total - total / 2);
    auto& manager = rig.make();

    CHECK(manager.flatCount() == total);
    CHECK(allPresets(manager.root()).size() == static_cast<size_t>(total));
    CHECK(noWarnings(manager.takeScanWarnings()));
}

TEST_CASE("Scan with exactly the preset limit lists every preset", "[presets_scan_limits]")
{
    Rig rig;
    writePresets(rig.temp.folder, "", "root", kMaxPresets / 2);
    writePresets(rig.temp.folder, "Sub", "sub", kMaxPresets - kMaxPresets / 2);
    auto& manager = rig.make();

    CHECK(manager.flatCount() == kMaxPresets);
    CHECK(allPresets(manager.root()).size() == static_cast<size_t>(kMaxPresets));
    const auto warnings = manager.takeScanWarnings();
    CHECK_FALSE(warnings.tooDeep);
    // Not asserted: whether exactly maxUserPresets presets counts as "too many" is undecided.
    WARN("exactly maxUserPresets presets: tooManyPresets = "
         << (warnings.tooManyPresets ? "true" : "false"));
}

TEST_CASE("Scan over the preset limit keeps exactly the limit and warns", "[presets_scan_limits]")
{
    Rig rig;
    const int total = kMaxPresets + kMaxPresets / 2;
    const int perFolder = total / 4;
    writePresets(rig.temp.folder, "", "root", perFolder);
    writePresets(rig.temp.folder, "A", "a", perFolder);
    writePresets(rig.temp.folder, "B/C", "c", perFolder);
    writePresets(rig.temp.folder, "D", "d", total - 3 * perFolder);
    auto& manager = rig.make();

    CHECK(manager.flatCount() == kMaxPresets);
    const auto presets = allPresets(manager.root());
    REQUIRE(presets.size() == static_cast<size_t>(kMaxPresets));
    std::set<juce::String> paths;
    for (const auto* preset : presets)
    {
        INFO("preset " << preset->relativePath);
        CHECK(preset->file.existsAsFile());
        paths.insert(preset->file.getFullPathName());
    }
    CHECK(paths.size() == presets.size());

    const auto warnings = manager.takeScanWarnings();
    CHECK(warnings.tooManyPresets);
    CHECK_FALSE(warnings.tooDeep);
    CHECK(warnings.any());
}

TEST_CASE("A preset at the deepest allowed level is found without a warning",
          "[presets_scan_limits]")
{
    Rig rig;
    const auto deepest = folderAtLevel(kMaxDepth);
    writePreset(rig.temp.folder, deepest, "AtLimit", 1.0);
    auto& manager = rig.make();

    auto path = pathParts(deepest);
    path.add("AtLimit");
    const auto& node = requirePath(manager.root(), path);
    CHECK_FALSE(node.isFolder);
    CHECK(node.file == rig.temp.folder.getChildFile(deepest + "/AtLimit.aspreset"));
    CHECK(noWarnings(manager.takeScanWarnings()));
}

TEST_CASE("A preset one level too deep is skipped with a warning; siblings are kept",
          "[presets_scan_limits]")
{
    Rig rig;
    writePreset(rig.temp.folder, folderAtLevel(kMaxDepth + 1), "TooDeep", 1.0);
    writePreset(rig.temp.folder, folderAtLevel(kMaxDepth), "AtLimit", 2.0);
    writePreset(rig.temp.folder, "", "AtRoot", 3.0);
    writePreset(rig.temp.folder, folderAtLevel(3, "s"), "Shallow", 4.0);
    auto& manager = rig.make();

    CHECK(countNamed(manager.root(), "TooDeep") == 0);
    CHECK(countNamed(manager.root(), "AtLimit") == 1);
    CHECK(countNamed(manager.root(), "AtRoot") == 1);
    CHECK(countNamed(manager.root(), "Shallow") == 1);
    CHECK(manager.flatCount() == 3);

    const auto warnings = manager.takeScanWarnings();
    CHECK(warnings.tooDeep);
    CHECK_FALSE(warnings.tooManyPresets);
    CHECK(warnings.any());
}

TEST_CASE("folderTree has no folder deeper than the depth limit", "[presets_scan_limits]")
{
    Rig rig;
    REQUIRE(rig.temp.folder.getChildFile(folderAtLevel(kMaxDepth + 2)).createDirectory());
    REQUIRE(rig.temp.folder.getChildFile(folderAtLevel(2, "s")).createDirectory());
    auto& manager = rig.make();

    const auto tree = manager.folderTree();
    CHECK(deepestFolderLevel(tree) == kMaxDepth);
    CHECK(findPath(tree, pathParts(folderAtLevel(kMaxDepth))) != nullptr);
    CHECK(findPath(tree, pathParts(folderAtLevel(kMaxDepth + 1))) == nullptr);
    CHECK(findPath(tree, {"s1", "s2"}) != nullptr);
}

TEST_CASE("takeScanWarnings reports once, combines scans and clears after cleanup",
          "[presets_scan_limits]")
{
    Rig rig;
    const auto user = rig.temp.folder;
    writePreset(user, folderAtLevel(kMaxDepth + 1), "TooDeep", 1.0);
    writePresets(user, "Many", "m", kMaxPresets + 1);
    auto& manager = rig.make();

    SECTION("flags are returned once, then empty")
    {
        const auto first = manager.takeScanWarnings();
        CHECK(first.tooManyPresets);
        CHECK(first.tooDeep);
        CHECK(first.any());
        CHECK(noWarnings(manager.takeScanWarnings()));
    }

    SECTION("a rescan after cleanup gives no warnings")
    {
        (void)manager.takeScanWarnings();
        REQUIRE(user.getChildFile("d1").deleteRecursively());
        REQUIRE(user.getChildFile("Many").deleteRecursively());
        writePreset(user, "", "Only", 0.0);
        manager.rescan();
        CHECK(manager.flatCount() == 1);
        CHECK(noWarnings(manager.takeScanWarnings()));
    }

    SECTION("warnings from two rescans before one take are combined")
    {
        (void)manager.takeScanWarnings();
        REQUIRE(user.getChildFile("Many").deleteRecursively());
        manager.rescan();
        REQUIRE(user.getChildFile("d1").deleteRecursively());
        writePresets(user, "Many", "m", kMaxPresets + 1);
        manager.rescan();
        const auto combined = manager.takeScanWarnings();
        CHECK(combined.tooDeep);
        CHECK(combined.tooManyPresets);
        CHECK(noWarnings(manager.takeScanWarnings()));
    }
}

TEST_CASE("A directory symlink back to its parent is not followed", "[presets_scan_limits]")
{
    Rig rig;
    const auto user = rig.temp.folder;
    writePreset(user, "A", "InA", 1.0);
    writePreset(user, "B", "InB", 2.0);
    const auto target = user.getChildFile("A");
    const auto link = target.getChildFile("loop");

    // MSVC's std::filesystem asks for an unprivileged symlink (works in Developer Mode).
    std::error_code error;
    std::filesystem::create_directory_symlink(nativePath(target), nativePath(link), error);
    if (error || !link.isSymbolicLink())
        SKIP("cannot create a directory symlink here: " << error.message());
    REQUIRE(link.getChildFile("InA.aspreset").existsAsFile());

    auto& manager = rig.make();
    CHECK(countNamed(manager.root(), "InA") == 1);
    CHECK(countNamed(manager.root(), "InB") == 1);
    CHECK(manager.flatCount() == 2);
    CHECK(findPath(manager.root(), {"A", "loop"}) == nullptr);
    CHECK(findPath(manager.folderTree(), {"A", "loop"}) == nullptr);
    CHECK(noWarnings(manager.takeScanWarnings()));

    std::filesystem::remove(nativePath(link), error);
}
