#pragma once

#include "../settings/UserSettings.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace analog::presets {

struct PresetConfig {
    juce::String pluginId;
    juce::String pluginName;
    juce::String extension = ".aspreset";
    juce::File userFolder;
    // Where the user folder choice is stored; null means UserSettings::shared().
    analog::settings::UserSettings *settings = nullptr;
    juce::StringArray excludedParameterIds;
    juce::StringArray excludedStateKeys;
    // Non-excluded state keys set to this value when a preset file has no entry for them.
    std::vector<std::pair<juce::String, juce::var>> stateDefaults;
    // Relative path such as "Bass/Warm Low.aspreset" -> file bytes.
    std::vector<std::pair<juce::String, juce::MemoryBlock>> factory;
    // Presets compiled into the plugin, in a fixed order. They are not shown in the browser; they
    // feed the host program list and are copied into the user folder as ordinary files.
    // Called only when they are needed, so a normal start never builds the list. Null: none.
    const std::vector<std::pair<juce::String, juce::MemoryBlock>> &(*embedded)() = nullptr;
};

struct ScanWarnings {
    bool tooManyPresets = false;
    bool tooDeep = false;

    bool any() const noexcept { return tooManyPresets || tooDeep; }
};

// Why a preset did or did not load; the UI picks its notice from this (naming inventory §10).
enum class LoadResult { loaded, unreadable, wrongPluginType, newerVersion };

struct PresetNode {
    juce::String name;
    juce::String relativePath;
    bool isFolder = false;
    bool isFactory = false;
    juce::File file;
    std::vector<PresetNode> children;
    int flatIndex = -1;
};

// Message thread only. No threads, no file watchers: the disk is read only in rescan(),
// load() and notesFor(), and written only by saveAs, overwriteCurrent and remove.
// A rescan() invalidates every PresetNode reference and pointer handed out before it.
class PresetManager final : private juce::AudioProcessorValueTreeState::Listener,
                            private juce::ValueTree::Listener {
  public:
    PresetManager(juce::AudioProcessorValueTreeState &state, PresetConfig config);
    ~PresetManager() override;

    const PresetNode &rescan();
    const PresetNode &root() const { return root_; }

    LoadResult loadWithResult(const PresetNode &node);
    bool load(const PresetNode &node) { return loadWithResult(node) == LoadResult::loaded; }
    // Replaces the file silently if one with the same name exists in that folder; ask first
    // with userPresetExists().
    bool saveAs(const juce::String &name, const juce::String &notes,
                const juce::String &relativeFolder);
    // True if a user preset file with this (sanitized) name exists in the folder. Reads the disk.
    bool userPresetExists(const juce::String &name, const juce::String &relativeFolder) const;
    // Resets every non-excluded parameter and state key to its built-in default (the parameter
    // defaults and config.stateDefaults) and clears the current preset name. Never reads presets.
    void initialize();
    bool overwriteCurrent();
    bool remove(const PresetNode &node);
    void loadNext();
    void loadPrevious();

    juce::String currentName() const;
    // True when the live parameters differ from the loaded preset as it was loaded or saved.
    // Recomputed only after a change; message thread only.
    bool isModified() const;
    const PresetNode *current() const;
    juce::String notesFor(const PresetNode &node) const;
    juce::File userFolder() const { return config_.userFolder; }
    // True when the user folder does not exist. The default folder is created at startup, so
    // this means a folder chosen with setUserFolder() was moved or deleted; it is never
    // re-created, and saving is refused until a folder is chosen again.
    bool userFolderMissing() const { return !config_.userFolder.isDirectory(); }

    // User folders only (no factory), empty ones included. Root = the user folder itself
    // (name "Presets", relativePath ""); every node has isFolder = true and file = its folder.
    // Folders deeper than maxFolderDepth are left out.
    PresetNode folderTree() const;
    // <user folder>/User, created (empty) on request; the default target for a new preset.
    juce::File defaultSaveFolder() const;
    // Switches the user folder (created if missing; a file or unwritable folder is rejected),
    // rescans and stores it under "presets.folder.<pluginId>" in the shared user settings.
    bool setUserFolder(const juce::File &folder);

    int embeddedCount() const noexcept { return static_cast<int>(embeddedFiles().size()); }
    juce::String embeddedName(int index) const;
    // Initialize, then apply the embedded preset (same as loading a file). False if invalid.
    bool loadEmbedded(int index);
    // Writes each embedded preset into the user folder unless a file of that name exists. Never
    // overwrites and never re-creates a missing folder. Called only when the folder has no
    // Default preset.
    void copyEmbeddedToUserFolder();

    // Flat list (display order, folders skipped), used for host program menus.
    int flatCount() const noexcept { return static_cast<int>(flat_.size()); }
    const PresetNode *nodeAtFlatIndex(int index) const;

    // Call after the host replaced the whole state (session load).
    void stateWasReplaced() noexcept { dirty_ = true; }

    // Returns the limits hit by scans since the last call, then clears them. Message thread only.
    ScanWarnings takeScanWarnings() noexcept { return std::exchange(pendingWarnings_, {}); }

    static constexpr int maxUserPresets = 1000;
    static constexpr int maxFolderDepth = 10;

    // State keys describing the loaded preset; never written to preset files. The values key
    // holds the preset's parameter values as "id:value,..." for the modified check.
    static constexpr const char *presetNameKey = "x_preset_name";
    static constexpr const char *presetPathKey = "x_preset_path";
    static constexpr const char *presetFactoryKey = "x_preset_factory";
    static constexpr const char *presetValuesKey = "x_preset_values";

  private:
    struct NotesCacheEntry {
        juce::Time modified;
        juce::String notes;
    };

    void parameterChanged(const juce::String &, float) override { dirty_ = true; }
    void valueTreePropertyChanged(juce::ValueTree &tree, const juce::Identifier &) override {
        if (tree == state_.state)
            dirty_ = true;
    }
    bool differsFromSavedValues() const;
    juce::String liveValues() const;
    bool isExcludedParameter(const juce::String &id) const;
    bool isExcludedStateKey(const juce::String &key) const;
    std::unique_ptr<juce::XmlElement> parseXml(const PresetNode &node) const;
    std::unique_ptr<juce::XmlElement> readXml(const PresetNode &node) const;
    std::unique_ptr<juce::XmlElement> buildXml(const juce::String &name,
                                               const juce::String &notes) const;
    void applyXml(const juce::XmlElement &xml);
    void setCurrent(const juce::String &name, const juce::String &relativePath, bool factory);
    std::vector<const PresetNode *> presetsInCurrentFolder() const;
    void loadAdjacent(int step);
    void buildFlatIndex();
    void mergeFactory();
    struct ScanProgress {
        int presetsFound = 0;
        bool stopped = false;
        ScanWarnings warnings;
    };
    void mergeUserFolder(const juce::File &folder, PresetNode &into, const juce::String &prefix,
                         int depth, ScanProgress &progress);
    void mergeUserFile(const juce::File &file, PresetNode &into, const juce::String &path,
                       ScanProgress &progress);
    juce::File userFileFor(const juce::String &name, const juce::String &relativeFolder) const;
    bool writeUserFile(const juce::File &file, const juce::String &name, const juce::String &notes);
    settings::UserSettings &settings() const;
    const std::vector<std::pair<juce::String, juce::MemoryBlock>> &embeddedFiles() const noexcept {
        static const std::vector<std::pair<juce::String, juce::MemoryBlock>> none;
        return config_.embedded != nullptr ? config_.embedded() : none;
    }
    bool hasDefaultPreset() const;
    void listenToParameters(bool attach);
    void buildFolderTree(const juce::File &folder, PresetNode &into, const juce::String &prefix,
                         int depth) const;

    juce::AudioProcessorValueTreeState &state_;
    PresetConfig config_;
    juce::StringArray listenedIds_;
    PresetNode root_;
    ScanWarnings pendingWarnings_;
    std::vector<const PresetNode *> flat_;
    mutable std::atomic<bool> dirty_{true};
    mutable bool modified_ = false;
    mutable std::map<juce::String, NotesCacheEntry> notesCache_;
};

} // namespace analog::presets
