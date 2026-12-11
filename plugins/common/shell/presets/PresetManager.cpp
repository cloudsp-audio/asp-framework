#include "PresetManager.h"

#include "../settings/UserSettings.h"

#include <algorithm>
#include <cmath>

namespace analog::presets {

namespace {

constexpr int fileFormatVersion = 1;
constexpr const char *rootTag = "AnalogPreset";
constexpr int savedValueDecimals = 6;
constexpr const char *defaultFolderName = "User";
constexpr double discreteTolerance = 1e-3;
constexpr double floatToleranceOfRange = 1e-4;

// Skipping links is what stops junction and symlink loops; the depth limit is a second guard.
bool isEnterableFolder(const juce::File &folder, int depthOfFolder, ScanWarnings *warnings) {
    if (folder.isSymbolicLink())
        return false;
    if (depthOfFolder <= PresetManager::maxFolderDepth)
        return true;
    if (warnings != nullptr)
        warnings->tooDeep = true;
    return false;
}

int compareNodes(const PresetNode &a, const PresetNode &b) {
    if (a.isFolder != b.isFolder)
        return a.isFolder ? -1 : 1;
    const int byName = a.name.compareNatural(b.name, false);
    if (byName != 0)
        return byName;
    if (a.isFactory != b.isFactory)
        return a.isFactory ? -1 : 1;
    return 0;
}

juce::String stripExtension(const juce::String &fileName, const juce::String &extension) {
    return fileName.endsWithIgnoreCase(extension)
               ? fileName.dropLastCharacters(extension.length())
               : fileName;
}

juce::String sanitizeComponent(const juce::String &text) {
    auto cleaned = text.removeCharacters("<>:\"/\\|?*").trim();
    while (cleaned.endsWithChar('.'))
        cleaned = cleaned.dropLastCharacters(1);
    return cleaned;
}

PresetNode &ensureFolder(PresetNode &parent, const juce::String &name, const juce::String &path) {
    for (auto &child : parent.children)
        if (child.isFolder && child.name.equalsIgnoreCase(name))
            return child;
    PresetNode folder;
    folder.name = name;
    folder.relativePath = path;
    folder.isFolder = true;
    parent.children.push_back(std::move(folder));
    return parent.children.back();
}

void pruneAndSort(PresetNode &node) {
    for (auto &child : node.children)
        if (child.isFolder)
            pruneAndSort(child);
    node.children.erase(std::remove_if(node.children.begin(), node.children.end(),
                                       [](const PresetNode &child) {
                                           return child.isFolder && child.children.empty();
                                       }),
                        node.children.end());
    std::stable_sort(node.children.begin(), node.children.end(),
                     [](const PresetNode &a, const PresetNode &b) { return compareNodes(a, b) < 0; });
}

juce::String notesText(const juce::XmlElement *xml) {
    const auto *notes = xml != nullptr ? xml->getChildByName("Notes") : nullptr;
    return notes != nullptr ? notes->getAllSubText().trim() : juce::String();
}

} // namespace

PresetManager::PresetManager(juce::AudioProcessorValueTreeState &state, PresetConfig config)
    : state_(state), config_(std::move(config)) {
    root_.isFolder = true;
    const auto stored =
        settings().getString("presets.folder." + config_.pluginId);
    const bool chosenFolder = stored.isNotEmpty() && juce::File::isAbsolutePath(stored);
    if (chosenFolder)
        config_.userFolder = juce::File(stored);
    if (!hasDefaultPreset()) {
        if (!chosenFolder)
            config_.userFolder.createDirectory();
        copyEmbeddedToUserFolder();
    }
    listenToParameters(true);
    state_.state.addListener(this);
}

PresetManager::~PresetManager() {
    state_.state.removeListener(this);
    listenToParameters(false);
}

bool PresetManager::isExcludedParameter(const juce::String &id) const {
    return config_.excludedParameterIds.contains(id);
}

bool PresetManager::isExcludedStateKey(const juce::String &key) const {
    return key == presetNameKey || key == presetPathKey || key == presetFactoryKey ||
           key == presetValuesKey || config_.excludedStateKeys.contains(key);
}

void PresetManager::listenToParameters(bool attach) {
    if (!attach) {
        for (const auto &id : listenedIds_)
            state_.removeParameterListener(id, this);
        listenedIds_.clear();
        return;
    }
    for (auto *parameter : state_.processor.getParameters())
        if (const auto *withId = dynamic_cast<juce::AudioProcessorParameterWithID *>(parameter))
            if (!isExcludedParameter(withId->paramID)) {
                listenedIds_.add(withId->paramID);
                state_.addParameterListener(withId->paramID, this);
            }
}

void PresetManager::mergeFactory() {
    for (const auto &entry : config_.factory) {
        const auto &path = entry.first;
        const auto parts = juce::StringArray::fromTokens(path, "/", "");
        if (parts.isEmpty())
            continue;
        PresetNode *folder = &root_;
        juce::String folderPath;
        for (int i = 0; i < parts.size() - 1; ++i) {
            folderPath += (folderPath.isEmpty() ? "" : "/") + parts[i];
            folder = &ensureFolder(*folder, parts[i], folderPath);
        }
        PresetNode preset;
        preset.name = stripExtension(parts[parts.size() - 1], config_.extension);
        preset.relativePath = path;
        preset.isFactory = true;
        folder->children.push_back(std::move(preset));
    }
}

void PresetManager::mergeUserFile(const juce::File &file, PresetNode &into,
                                  const juce::String &path, ScanProgress &progress) {
    PresetNode preset;
    preset.name = stripExtension(file.getFileName(), config_.extension);
    preset.relativePath = path;
    preset.file = file;
    into.children.push_back(std::move(preset));
    if (++progress.presetsFound >= maxUserPresets) {
        progress.stopped = true;
        progress.warnings.tooManyPresets = true;
    }
}

void PresetManager::mergeUserFolder(const juce::File &folder, PresetNode &into,
                                    const juce::String &prefix, int depth,
                                    ScanProgress &progress) {
    for (const auto &entry :
         juce::RangedDirectoryIterator(folder, false, "*", juce::File::findFilesAndDirectories)) {
        if (progress.stopped)
            return;
        const auto file = entry.getFile();
        const auto path = prefix + file.getFileName();
        if (entry.isDirectory()) {
            if (!isEnterableFolder(file, depth + 1, &progress.warnings))
                continue;
            auto &child = ensureFolder(into, file.getFileName(), path);
            mergeUserFolder(file, child, path + "/", depth + 1, progress);
        } else if (file.getFileName().endsWithIgnoreCase(config_.extension)) {
            mergeUserFile(file, into, path, progress);
        }
    }
}

void PresetManager::buildFlatIndex() {
    flat_.clear();
    const auto visit = [this](auto &&self, PresetNode &node) -> void {
        for (auto &child : node.children) {
            if (child.isFolder) {
                self(self, child);
            } else {
                child.flatIndex = static_cast<int>(flat_.size());
                flat_.push_back(&child);
            }
        }
    };
    visit(visit, root_);
}

const PresetNode &PresetManager::rescan() {
    root_ = {};
    root_.isFolder = true;
    flat_.clear();
    mergeFactory();
    if (config_.userFolder != juce::File() && config_.userFolder.isDirectory()) {
        ScanProgress progress;
        mergeUserFolder(config_.userFolder, root_, {}, 0, progress);
        pendingWarnings_.tooManyPresets |= progress.warnings.tooManyPresets;
        pendingWarnings_.tooDeep |= progress.warnings.tooDeep;
    }
    pruneAndSort(root_);
    buildFlatIndex();
    return root_;
}

settings::UserSettings &PresetManager::settings() const {
    return config_.settings != nullptr ? *config_.settings : settings::UserSettings::shared();
}

void PresetManager::buildFolderTree(const juce::File &folder, PresetNode &into,
                                    const juce::String &prefix, int depth) const {
    for (const auto &entry :
         juce::RangedDirectoryIterator(folder, false, "*", juce::File::findDirectories)) {
        const auto file = entry.getFile();
        if (!isEnterableFolder(file, depth + 1, nullptr))
            continue;
        PresetNode child;
        child.name = file.getFileName();
        child.relativePath = prefix + child.name;
        child.isFolder = true;
        child.file = file;
        buildFolderTree(file, child, child.relativePath + "/", depth + 1);
        into.children.push_back(std::move(child));
    }
    std::stable_sort(into.children.begin(), into.children.end(),
                     [](const PresetNode &a, const PresetNode &b) { return compareNodes(a, b) < 0; });
}

PresetNode PresetManager::folderTree() const {
    PresetNode tree;
    tree.name = "Presets";
    tree.isFolder = true;
    tree.file = config_.userFolder;
    if (config_.userFolder.isDirectory())
        buildFolderTree(config_.userFolder, tree, {}, 0);
    return tree;
}

juce::File PresetManager::defaultSaveFolder() const {
    if (userFolderMissing())
        return {};
    const auto folder = config_.userFolder.getChildFile(defaultFolderName);
    folder.createDirectory();
    return folder;
}

bool PresetManager::setUserFolder(const juce::File &folder) {
    if (folder == juce::File() || folder.existsAsFile() || !folder.createDirectory() ||
        !folder.hasWriteAccess())
        return false;
    config_.userFolder = folder;
    if (!hasDefaultPreset())
        copyEmbeddedToUserFolder();
    notesCache_.clear();
    state_.state.removeProperty(presetPathKey, nullptr);
    rescan();
    settings().setString("presets.folder." + config_.pluginId,
                                               folder.getFullPathName());
    return true;
}

juce::String PresetManager::embeddedName(int index) const {
    if (index < 0 || index >= embeddedCount())
        return {};
    return stripExtension(embeddedFiles()[static_cast<size_t>(index)].first.fromLastOccurrenceOf("/", false, false),
                          config_.extension);
}

bool PresetManager::loadEmbedded(int index) {
    if (index < 0 || index >= embeddedCount())
        return false;
    const auto &entry = embeddedFiles()[static_cast<size_t>(index)];
    const auto xml = juce::XmlDocument::parse(juce::String::fromUTF8(
        static_cast<const char *>(entry.second.getData()), static_cast<int>(entry.second.getSize())));
    if (xml == nullptr || !xml->hasTagName(rootTag) ||
        xml->getStringAttribute("plugin") != config_.pluginId ||
        xml->getIntAttribute("version", fileFormatVersion) > fileFormatVersion)
        return false;
    applyXml(*xml);
    setCurrent(embeddedName(index), entry.first, false);
    return true;
}

// A folder that holds the root-level Default preset counts as set up: nothing is decoded,
// checked or copied into it.
bool PresetManager::hasDefaultPreset() const {
    return config_.userFolder != juce::File() &&
           config_.userFolder.getChildFile("Default" + config_.extension).existsAsFile();
}

void PresetManager::copyEmbeddedToUserFolder() {
    if (userFolderMissing() || embeddedFiles().empty())
        return;
    for (const auto &entry : embeddedFiles()) {
        const auto file = config_.userFolder.getChildFile(entry.first);
        if (!file.isAChildOf(config_.userFolder) || file.exists() ||
            !file.getParentDirectory().createDirectory())
            continue;
        juce::TemporaryFile temporary(file);
        if (temporary.getFile().replaceWithData(entry.second.getData(), entry.second.getSize()))
            temporary.overwriteTargetFileWithTemporary();
    }
}

const PresetNode *PresetManager::nodeAtFlatIndex(int index) const {
    return index >= 0 && index < flatCount() ? flat_[static_cast<size_t>(index)] : nullptr;
}

juce::String PresetManager::currentName() const {
    return state_.state.getProperty(presetNameKey).toString();
}

const PresetNode *PresetManager::current() const {
    const auto path = state_.state.getProperty(presetPathKey).toString();
    if (path.isNotEmpty()) {
        const bool factory = static_cast<bool>(state_.state.getProperty(presetFactoryKey));
        for (const auto *node : flat_)
            if (node->relativePath == path && node->isFactory == factory)
                return node;
        return nullptr;
    }
    const auto name = currentName();
    if (name.isEmpty())
        return nullptr;
    for (const auto *node : flat_)
        if (node->name == name)
            return node;
    return nullptr;
}

void PresetManager::setCurrent(const juce::String &name, const juce::String &relativePath,
                               bool factory) {
    state_.state.setProperty(presetNameKey, name, nullptr);
    state_.state.setProperty(presetPathKey, relativePath, nullptr);
    state_.state.setProperty(presetFactoryKey, factory, nullptr);
    state_.state.setProperty(presetValuesKey, liveValues(), nullptr);
    // The saved values change even when no parameter does, so the modified flag is recomputed.
    dirty_ = true;
}

juce::String PresetManager::liveValues() const {
    juce::StringArray entries;
    for (auto *parameter : state_.processor.getParameters())
        if (const auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(parameter);
            ranged != nullptr && !isExcludedParameter(ranged->paramID))
            entries.add(ranged->paramID + ":" +
                        juce::String(static_cast<double>(ranged->convertFrom0to1(ranged->getValue())),
                                     savedValueDecimals));
    return entries.joinIntoString(",");
}

bool PresetManager::differsFromSavedValues() const {
    std::map<juce::String, double> saved;
    for (const auto &entry :
         juce::StringArray::fromTokens(state_.state.getProperty(presetValuesKey).toString(), ",", ""))
        saved[entry.upToLastOccurrenceOf(":", false, false)] =
            entry.fromLastOccurrenceOf(":", false, false).getDoubleValue();
    if (saved.empty())
        return false;
    for (auto *parameter : state_.processor.getParameters()) {
        const auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(parameter);
        if (ranged == nullptr || isExcludedParameter(ranged->paramID))
            continue;
        const auto range = ranged->getNormalisableRange();
        const auto found = saved.find(ranged->paramID);
        const double wanted = found != saved.end() ? found->second
                                                  : range.convertFrom0to1(ranged->getDefaultValue());
        const double tolerance = ranged->isDiscrete()
                                     ? discreteTolerance
                                     : floatToleranceOfRange * (range.end - range.start);
        if (std::abs(ranged->convertFrom0to1(ranged->getValue()) - wanted) > tolerance)
            return true;
    }
    return false;
}

bool PresetManager::isModified() const {
    if (dirty_.exchange(false))
        modified_ = differsFromSavedValues();
    return modified_;
}

std::unique_ptr<juce::XmlElement> PresetManager::parseXml(const PresetNode &node) const {
    if (node.isFactory) {
        for (const auto &entry : config_.factory)
            if (entry.first == node.relativePath)
                return juce::XmlDocument::parse(
                    juce::String::fromUTF8(static_cast<const char *>(entry.second.getData()),
                                           static_cast<int>(entry.second.getSize())));
        return nullptr;
    }
    return node.file.existsAsFile() ? juce::XmlDocument::parse(node.file) : nullptr;
}

std::unique_ptr<juce::XmlElement> PresetManager::readXml(const PresetNode &node) const {
    auto xml = parseXml(node);
    if (xml == nullptr || !xml->hasTagName(rootTag) ||
        xml->getStringAttribute("plugin") != config_.pluginId)
        return nullptr;
    return xml;
}

void PresetManager::applyXml(const juce::XmlElement &xml) {
    std::map<juce::String, double> values;
    for (const auto *child : xml.getChildWithTagNameIterator("Param"))
        values[child->getStringAttribute("id")] = child->getDoubleAttribute("value");

    for (auto *parameter : state_.processor.getParameters()) {
        auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(parameter);
        if (ranged == nullptr || isExcludedParameter(ranged->paramID))
            continue;
        const auto found = values.find(ranged->paramID);
        const float target = found != values.end()
                                 ? ranged->convertTo0to1(static_cast<float>(found->second))
                                 : ranged->getDefaultValue();
        ranged->beginChangeGesture();
        ranged->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, target));
        ranged->endChangeGesture();
    }

    juce::StringArray seenKeys;
    for (const auto *child : xml.getChildWithTagNameIterator("State")) {
        const auto key = child->getStringAttribute("key");
        if (key.isNotEmpty() && !isExcludedStateKey(key)) {
            state_.state.setProperty(key, child->getStringAttribute("value"), nullptr);
            seenKeys.add(key);
        }
    }
    for (const auto &entry : config_.stateDefaults)
        if (!seenKeys.contains(entry.first) && !isExcludedStateKey(entry.first))
            state_.state.setProperty(entry.first, entry.second, nullptr);
}

LoadResult PresetManager::loadWithResult(const PresetNode &node) {
    if (node.isFolder)
        return LoadResult::unreadable;
    const auto xml = parseXml(node);
    if (xml == nullptr || !xml->hasTagName(rootTag))
        return LoadResult::unreadable;
    if (xml->getStringAttribute("plugin") != config_.pluginId)
        return LoadResult::wrongPluginType;
    if (xml->getIntAttribute("version", fileFormatVersion) > fileFormatVersion)
        return LoadResult::newerVersion;
    applyXml(*xml);
    setCurrent(node.name, node.relativePath, node.isFactory);
    return LoadResult::loaded;
}

std::unique_ptr<juce::XmlElement> PresetManager::buildXml(const juce::String &name,
                                                          const juce::String &notes) const {
    auto xml = std::make_unique<juce::XmlElement>(rootTag);
    xml->setAttribute("plugin", config_.pluginId);
    xml->setAttribute("version", fileFormatVersion);
    xml->setAttribute("name", name);
    xml->createNewChildElement("Notes")->addTextElement(notes);
    for (auto *parameter : state_.processor.getParameters()) {
        const auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(parameter);
        if (ranged == nullptr || isExcludedParameter(ranged->paramID))
            continue;
        auto *element = xml->createNewChildElement("Param");
        element->setAttribute("id", ranged->paramID);
        element->setAttribute("value",
                              static_cast<double>(ranged->convertFrom0to1(ranged->getValue())));
    }
    const auto &tree = state_.state;
    for (int i = 0; i < tree.getNumProperties(); ++i) {
        const auto key = tree.getPropertyName(i);
        if (isExcludedStateKey(key.toString()))
            continue;
        auto *element = xml->createNewChildElement("State");
        element->setAttribute("key", key.toString());
        element->setAttribute("value", tree.getProperty(key).toString());
    }
    return xml;
}

juce::File PresetManager::userFileFor(const juce::String &name,
                                      const juce::String &relativeFolder) const {
    const auto cleanName = sanitizeComponent(name);
    if (cleanName.isEmpty() || userFolderMissing())
        return {};
    auto folder = config_.userFolder;
    for (const auto &part : juce::StringArray::fromTokens(relativeFolder, "/\\", "")) {
        const auto clean = sanitizeComponent(part);
        if (clean.isEmpty())
            continue;
        if (clean == "..")
            return {};
        folder = folder.getChildFile(clean);
    }
    const auto file = folder.getChildFile(cleanName + config_.extension);
    return file.isAChildOf(config_.userFolder) ? file : juce::File();
}

bool PresetManager::writeUserFile(const juce::File &file, const juce::String &name,
                                  const juce::String &notes) {
    if (userFolderMissing())
        return false;
    if (!file.getParentDirectory().createDirectory())
        return false;
    const auto xml = buildXml(name, notes);
    juce::TemporaryFile temporary(file);
    if (!xml->writeTo(temporary.getFile()))
        return false;
    return temporary.overwriteTargetFileWithTemporary();
}

bool PresetManager::saveAs(const juce::String &name, const juce::String &notes,
                           const juce::String &relativeFolder) {
    const auto file = userFileFor(name, relativeFolder);
    if (file == juce::File())
        return false;
    const auto cleanName = sanitizeComponent(name);
    if (!writeUserFile(file, cleanName, notes))
        return false;
    const auto relative = file.getRelativePathFrom(config_.userFolder).replaceCharacter('\\', '/');
    notesCache_.erase(file.getFullPathName());
    rescan();
    setCurrent(cleanName, relative, false);
    return true;
}

bool PresetManager::userPresetExists(const juce::String &name,
                                     const juce::String &relativeFolder) const {
    const auto file = userFileFor(name, relativeFolder);
    return file != juce::File() && file.existsAsFile();
}

void PresetManager::initialize() {
    for (const auto &[key, value] : config_.stateDefaults)
        if (!isExcludedStateKey(key))
            state_.state.setProperty(key, value, nullptr);
    for (auto *parameter : state_.processor.getParameters()) {
        auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(parameter);
        if (ranged == nullptr || isExcludedParameter(ranged->paramID))
            continue;
        ranged->beginChangeGesture();
        ranged->setValueNotifyingHost(ranged->getDefaultValue());
        ranged->endChangeGesture();
    }
    for (const auto *key : {presetNameKey, presetPathKey, presetFactoryKey, presetValuesKey})
        state_.state.removeProperty(key, nullptr);
    dirty_ = true;
}

bool PresetManager::overwriteCurrent() {
    const auto *node = current();
    if (node == nullptr || node->isFactory)
        return false;
    const auto file = node->file;
    const auto name = node->name;
    const auto notes = notesFor(*node);
    if (!writeUserFile(file, name, notes))
        return false;
    notesCache_.erase(file.getFullPathName());
    state_.state.setProperty(presetValuesKey, liveValues(), nullptr);
    return true;
}

bool PresetManager::remove(const PresetNode &node) {
    if (node.isFolder || node.isFactory || !node.file.existsAsFile())
        return false;
    const auto file = node.file;
    if (!file.moveToTrash() && !file.deleteFile())
        return false;
    notesCache_.erase(file.getFullPathName());
    rescan();
    return true;
}

namespace {

const PresetNode *findParentFolder(const PresetNode &folder, const PresetNode *target) {
    for (const auto &child : folder.children) {
        if (&child == target)
            return &folder;
        if (child.isFolder)
            if (const auto *found = findParentFolder(child, target))
                return found;
    }
    return nullptr;
}

} // namespace

std::vector<const PresetNode *> PresetManager::presetsInCurrentFolder() const {
    const auto *active = current();
    const auto *folder = active == nullptr ? &root_ : findParentFolder(root_, active);
    std::vector<const PresetNode *> presets;
    if (folder == nullptr)
        return presets;
    for (const auto &child : folder->children)
        if (!child.isFolder)
            presets.push_back(&child);
    return presets;
}

void PresetManager::loadAdjacent(int step) {
    const auto presets = presetsInCurrentFolder();
    if (presets.empty())
        return;
    const auto *active = current();
    const int count = static_cast<int>(presets.size());
    if (active == nullptr) {
        load(*presets[step > 0 ? 0 : count - 1]);
        return;
    }
    if (count == 1)
        return;
    const auto position = std::find(presets.begin(), presets.end(), active) - presets.begin();
    load(*presets[static_cast<size_t>((position + step + count) % count)]);
}

void PresetManager::loadNext() { loadAdjacent(1); }

void PresetManager::loadPrevious() { loadAdjacent(-1); }

juce::String PresetManager::notesFor(const PresetNode &node) const {
    if (node.isFolder)
        return {};
    if (node.isFactory)
        return notesText(readXml(node).get());
    const auto key = node.file.getFullPathName();
    const auto modified = node.file.getLastModificationTime();
    const auto cached = notesCache_.find(key);
    if (cached != notesCache_.end() && cached->second.modified == modified)
        return cached->second.notes;
    const auto text = notesText(readXml(node).get());
    notesCache_[key] = {modified, text};
    return text;
}

} // namespace analog::presets
