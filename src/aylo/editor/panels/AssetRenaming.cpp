/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AssetRenaming
*/

#include "AssetRenaming.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Panels.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/console/ConsoleLog.hpp"
#include "editor/refactor/AssetRename.hpp"
#include "editor/scene/KeptEditor.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleFiles.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"

namespace aylo::editor::panels {

namespace {
namespace capsule = plugins::capsule;
constexpr std::string_view kAssetsPrefix = "assets/";  ///< Before the path of an asset in a RenameReport.

/// @brief Says @p line in the Console, if the output is captured.
void say(const EditorState& state, std::string_view line) {
    if (state.console) {
        state.console->addLine(line);
    }
}

/// @return @p path, or where @p rename took it.
std::string moved(const refactor::AssetRename& rename, const std::string& path) {
    return refactor::movedPath(rename, path).value_or(path);
}

/// @brief Gives what the editor has open the names @p rename changed: its paths, and the text of what is not saved.
/// @return The paths of the unsaved capsules that moved or name what moved.
std::vector<std::string> renameKept(scene::KeptEditor& kept, const refactor::AssetRename& rename) {
    std::unordered_map<capsule::CapsuleId, scene::ActorView> views;
    for (std::string& actor : kept.actors) {
        const auto view = kept.views.find(capsule::CapsuleId::fromPath(actor));
        actor = moved(rename, actor);
        if (view != kept.views.end()) {
            views.emplace(capsule::CapsuleId::fromPath(actor), view->second);
        }
    }
    kept.views = std::move(views);
    kept.scene = moved(rename, kept.scene);
    kept.shown = moved(rename, kept.shown);
    kept.selection.capsule = moved(rename, kept.selection.capsule);
    std::vector<std::string> touched;
    for (scene::KeptCapsule& unsaved : kept.unsaved) {
        const std::string before = std::exchange(unsaved.path, moved(rename, unsaved.path));
        refactor::RenamedText renamed =
            refactor::applyRename(unsaved.text, refactor::GameFile{.before = before, .after = unsaved.path}, rename);
        if (renamed.count > 0 || before != unsaved.path) {
            touched.push_back(unsaved.path);
        }
        unsaved.text = std::move(renamed.text);
    }
    return touched;
}

/// @return Whether @p rename moves a file the editor has open in a tab.
bool movesOpenFile(const scene::KeptEditor& kept, const refactor::AssetRename& rename) {
    const auto moves = [&](const std::string& path) { return refactor::movedPath(rename, path).has_value(); };
    return moves(kept.scene) || std::ranges::any_of(kept.actors, moves);
}

/// @brief Forgets the paths @p rename moved: the capsules would go on asking for a file that is gone.
void forgetPaths(EditorState& state, const refactor::AssetRename& rename) {
    auto capsules = state.world->getResources().getMut<capsule::Capsules>();
    if (!capsules) {
        return;
    }
    std::vector<core::asset::AssetId> gone;
    for (const auto& [id, path] : capsules->getAssetPaths()) {
        if (refactor::movedPath(rename, std::string_view{path}.substr(0, path.find('#')))) {
            gone.push_back(id);
        }
    }
    for (const core::asset::AssetId id : gone) {
        capsules->forgetAssetPath(id);
    }
}

/// @brief Reads again the capsules whose file changed or moved, but the @p unsaved ones, whose text is
/// kept.
void readCapsules(EditorState& state, const std::vector<std::string>& paths,
                  const std::vector<scene::KeptCapsule>& unsaved) {
    std::vector<std::string> read;
    std::vector<capsule::CapsuleId> kept;
    for (const scene::KeptCapsule& one : unsaved) {
        kept.push_back(capsule::CapsuleId::fromPath(one.path));
    }
    if (auto files = state.world->getResources().getMut<capsule::CapsuleFiles>()) {
        files->setUnsaved(kept);
        for (const std::string& path : paths) {
            if (std::ranges::find(unsaved, path, &scene::KeptCapsule::path) != unsaved.end()) {
                files->keepOverFile(path);  // for the hot reload, which sees its file written too
            }
        }
    }
    for (const std::string& path : paths) {
        if (std::ranges::find(unsaved, path, &scene::KeptCapsule::path) == unsaved.end()) {
            read.push_back(path);
        }
    }
    for (const std::string& error : scene::readFiles(*state.world, read)) {
        say(state, error);
    }
}

/// @return The capsule files of the assets that @p report changed or @p rename moved, by their path now.
std::vector<std::string> capsulesOf(const EditorState& state, const refactor::AssetRename& rename,
                                    const refactor::RenameReport& report) {
    std::vector<std::string> capsules;
    const auto add = [&](std::string path) {
        if (capsule::format::isCapsuleFile(path) && std::ranges::find(capsules, path) == capsules.end()) {
            capsules.push_back(std::move(path));
        }
    };
    for (const refactor::RenameReport::Changed& changed : report.changed) {
        if (changed.path.starts_with(kAssetsPrefix)) {
            add(changed.path.substr(kAssetsPrefix.size()));
        }
    }
    if (!rename.folder) {
        add(rename.to);
        return capsules;
    }
    std::error_code error;
    for (const auto& entry : std::filesystem::recursive_directory_iterator{state.assets / rename.to, error}) {
        add(entry.path().lexically_relative(state.assets).generic_string());
    }
    return capsules;
}

/// @brief Has what the editor shows follow @p rename, which changed or moved the files @p changed.
void followInEditor(EditorState& state, const refactor::AssetRename& rename, const std::vector<std::string>& changed) {
    scene::KeptEditor kept = state.session->kept.value_or(scene::KeptEditor{});
    const bool reopen = movesOpenFile(kept, rename);
    const std::vector<std::string> touched = renameKept(kept, rename);
    forgetPaths(state, rename);
    // Their steps hold the old names: an undo would bring them back.
    for (const std::string& path : changed) {
        state.history.forget(capsule::CapsuleId::fromPath(path));
    }
    state.keptChanged = true;
    if (reopen) {
        closePrefab(state);
        state.scene.reset();
        state.unsaved.clear();
        for (const scene::KeptCapsule& one : kept.unsaved) {
            state.history.forget(capsule::CapsuleId::fromPath(one.path));
        }
        readCapsules(state, changed, kept.unsaved);
        state.session->kept = std::move(kept);
        restoreEditor(state);
    } else {
        readCapsules(state, changed, kept.unsaved);
        std::erase_if(kept.unsaved, [&](const scene::KeptCapsule& one) {
            return std::ranges::find(touched, one.path) == touched.end();
        });
        scene::RestoredCapsules restored;
        if (auto capsules = state.world->getResources().getMut<capsule::Capsules>()) {
            restored = scene::restoreCapsules(kept.unsaved, state.world->getComponents(), *capsules);
        }
        for (const std::string& path : restored.restored) {
            state.history.forget(capsule::CapsuleId::fromPath(path));
            scene::respawn(*state.world, capsule::CapsuleId::fromPath(path));
        }
        for (const std::string& error : restored.errors) {
            say(state, error);
        }
    }
    if (const auto inspected = refactor::movedPath(rename, state.inspectedAsset)) {
        state.inspectAsset(*inspected, state.inspectedKind);
    }
}

/// @return Which document other than a scene has changes that are not saved: a rename writes the files again, and they
/// would be lost; "": none.
std::string_view unsavedDocument(const EditorState& state) {
    if (state.materialUnsaved) {
        return "the material in the Inspector";
    }
    if (!state.unsavedEffects.empty()) {
        return "the particle effect in the Particles panel";
    }
    return state.unsavedGraphs.empty() ? std::string_view{} : "the graph in the Animator panel";
}

/// @return Why @p text cannot be the name of what is at @p from, to be at @p to; "": it can.
std::string whyNot(const EditorState& state, const std::filesystem::path& from, const std::filesystem::path& to,
                   std::string_view text) {
    if (text.empty() || text == "." || text == ".." || text.find_first_of("/\\\"'`#") != std::string_view::npos) {
        return std::format("'{}' cannot be a name", text);
    }
    std::error_code error;
    // The same file under another case, where the disk does not tell them apart, is no other file.
    if (std::filesystem::exists(to, error) && !std::filesystem::equivalent(from, to, error)) {
        return std::format("{} exists already", to.filename().string());
    }
    if (state.play.isPlaying()) {
        return "Stop the game before renaming a file";
    }
    if (const std::string_view unsaved = unsavedDocument(state); !unsaved.empty()) {
        return std::format("Save {} first: a rename writes the files that name this one", unsaved);
    }
    return {};
}

/// @brief Says in the Console what @p report holds, and sums it up on the status line.
void tell(EditorState& state, const refactor::AssetRename& rename, const refactor::RenameReport& report) {
    state.status =
        std::format("Renamed {} to {}: {}", rename.from, std::filesystem::path{rename.to}.filename().string(),
                    report.changed.empty() ? std::string{"no other file named it"}
                                           : std::format("{} file{} changed (see the Console)", report.changed.size(),
                                                         report.changed.size() == 1 ? "" : "s"));
    say(state, std::format("[editor] Renamed {} to {}", rename.from, rename.to));
    for (const refactor::RenameReport::Changed& changed : report.changed) {
        say(state, std::format("[editor]   {}: {} name{} changed", changed.path, changed.count,
                               changed.count == 1 ? "" : "s"));
    }
    for (const std::string& path : report.failed) {
        say(state, std::format("[editor]   error: could not write {}, which names it", path));
    }
    for (const std::string& path : report.mentions) {
        say(state, std::format("[editor]   warning: {} still has the old name in its text: look at it", path));
    }
}
}  // namespace

std::string shownName(std::string_view name, AssetKind kind) {
    // A file of an unknown kind keeps it: nothing else says what it is.
    const std::string stem = std::filesystem::path{name}.stem().string();
    return kind == AssetKind::kFolder || kind == AssetKind::kOther || stem.empty() ? std::string{name} : stem;
}

bool renameAsset(EditorState& state, AssetRoot root, const std::string& relative, std::string_view text) {
    const bool inAssets = root == AssetRoot::kAssets;
    const std::filesystem::path& base = inAssets ? state.assets : state.scripts;
    const std::filesystem::path from = base / relative;
    std::error_code error;
    const bool folder = std::filesystem::is_directory(from, error);
    std::string name{text};
    if (const std::string extension = from.extension().string(); !folder && !name.ends_with(extension)) {
        name += extension;
    }
    const std::filesystem::path to = from.parent_path() / name;
    if (to == from) {
        return false;
    }
    if (std::string problem = whyNot(state, from, to, text); !problem.empty()) {
        state.status = std::move(problem);
        return false;
    }
    keepEditor(state);
    std::filesystem::rename(from, to, error);
    if (error) {
        state.status = std::format("'{}': {}", relative, error.message());
        return false;
    }
    const refactor::AssetRename rename{
        .where = inAssets ? refactor::GameFolder::kAssets : refactor::GameFolder::kScripts,
        .from = relative,
        .to = to.lexically_relative(base).generic_string(),
        .folder = folder};
    const refactor::RenameReport report = refactor::updateReferences(state.assets.parent_path(), rename);
    if (inAssets) {
        followInEditor(state, rename, capsulesOf(state, rename, report));
    }
    state.assetSelected = moved(rename, state.assetSelected);
    tell(state, rename, report);
    return true;
}

}  // namespace aylo::editor::panels
