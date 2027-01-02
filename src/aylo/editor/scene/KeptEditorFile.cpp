/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** KeptEditorFile
*/

#include "KeptEditorFile.hpp"

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <istream>
#include <locale>
#include <optional>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

#include "core/hash/NameHash.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/Gizmo.hpp"
#include "editor/scene/Isolation.hpp"
#include "editor/scene/KeptEditor.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::editor::scene {
namespace {
using plugins::capsule::CapsuleId;

/// @return @p camera as numbers in a row.
std::string writeCamera(const SceneCamera& camera) {
    return std::format("{} {} {} {} {} {} {} {} {} {} {}", camera.mode == SceneMode::k3D ? 3 : 2, camera.pivot.x,
                       camera.pivot.y, camera.pivot.z, camera.yaw, camera.pitch, camera.distance, camera.fieldOfView,
                       camera.center.x, camera.center.y, camera.zoom);
}

/// @return The camera whose numbers start @p line, which is left after them; nothing if one makes no sense.
std::optional<SceneCamera> readCamera(std::istream& line) {
    SceneCamera camera;
    int mode = 0;
    line >> mode >> camera.pivot.x >> camera.pivot.y >> camera.pivot.z >> camera.yaw >> camera.pitch >>
        camera.distance >> camera.fieldOfView >> camera.center.x >> camera.center.y >> camera.zoom;
    if (!line || (mode != 2 && mode != 3) || camera.distance <= 0.0F || camera.zoom <= 0.0F ||
        camera.fieldOfView <= 0.0F) {
        return std::nullopt;
    }
    camera.mode = mode == 3 ? SceneMode::k3D : SceneMode::k2D;
    return camera;
}

/// @return @p light as numbers in a row.
std::string writeLight(const EditorLight& light) {
    return std::format("{} {} {} {} {} {} {} {} {} {} {}", static_cast<int>(light.mode), light.heading, light.height,
                       light.color.x, light.color.y, light.color.z, light.intensity, light.ambient.x, light.ambient.y,
                       light.ambient.z, light.shadows ? 1 : 0);
}

/// @return The light whose numbers @p line holds; nothing if one makes no sense.
std::optional<EditorLight> readLight(std::istream& line) {
    EditorLight light;
    int mode = 0;
    int shadows = 0;
    line >> mode >> light.heading >> light.height >> light.color.x >> light.color.y >> light.color.z >>
        light.intensity >> light.ambient.x >> light.ambient.y >> light.ambient.z >> shadows;
    if (!line || mode < 0 || mode > static_cast<int>(EditorLightMode::kNever)) {
        return std::nullopt;
    }
    light.mode = static_cast<EditorLightMode>(mode);
    light.shadows = shadows != 0;
    return light;
}

/// @return What is left of @p line, without the blank before it.
std::string restOf(std::istream& line) {
    std::string rest;
    line >> std::ws;
    std::getline(line, rest);
    return rest;
}

/// @brief Reads the line @p line, named @p key, in @p kept.
void readLine(KeptEditor& kept, std::string_view key, std::istream& line) {
    if (key == "scene") {
        kept.scene = restOf(line);
    } else if (key == "shown") {
        kept.shown = restOf(line);
    } else if (key == "actor") {
        ActorView view{.framed = true};
        const std::optional<SceneCamera> camera = readCamera(line);
        const std::string path = restOf(line);
        if (camera && !path.empty()) {
            view.camera = *camera;
            kept.actors.push_back(path);
            kept.views.emplace(CapsuleId::fromPath(path), view);
        }
    } else if (key == "camera") {
        kept.camera = readCamera(line).value_or(kept.camera);
    } else if (key == "tool") {
        int tool = 0;
        if (line >> tool && tool >= 0 && tool <= static_cast<int>(GizmoTool::kScale)) {
            kept.gizmoTool = static_cast<GizmoTool>(tool);
        }
    } else if (key == "selected-in") {
        kept.selection.capsule = restOf(line);
    } else if (key == "selected") {
        kept.selection.nodes.push_back(restOf(line));
    } else if (key == "light") {
        kept.view.light = readLight(line).value_or(kept.view.light);
    } else if (key == "shows") {
        line >> kept.view.showGrid >> kept.view.showCameraInset >> kept.view.showColliders >>
            kept.view.showAllColliders;
        if (bool bones = false; line >> bones) {  // none in the file of an older editor
            kept.view.showBones = bones;
        }
    } else if (key == "autosave") {
        line >> kept.view.autoSaveGraphs;
    } else if (key == "assets" || key == "scripts") {
        kept.view.inScripts = key == "scripts";
        kept.view.folder = restOf(line);
    }
}
}  // namespace

std::filesystem::path keptEditorFile(const std::filesystem::path& cache, const std::filesystem::path& game) {
    std::error_code error;
    const std::filesystem::path whole = std::filesystem::weakly_canonical(game, error);
    const std::filesystem::path& known = error ? game : whole;
    const std::u8string path = known.generic_u8string();
    // Most games are in a folder named `game`: the one above says more.
    std::filesystem::path name = known.filename() == "game" ? known.parent_path().filename() : known.filename();
    name += std::format("-{:016x}.txt", core::hash::hashName(std::string{path.begin(), path.end()}));
    return cache / "games" / name;
}

std::string writeKeptEditor(const KeptEditor& kept, std::string_view start) {
    std::string text = std::format("start {}\nscene {}\n", start, kept.scene);
    for (const std::string& actor : kept.actors) {
        const auto view = kept.views.find(CapsuleId::fromPath(actor));
        text += std::format("actor {} {}\n",
                            writeCamera(view == kept.views.end() ? SceneCamera{} : view->second.camera), actor);
    }
    text += std::format("shown {}\ncamera {}\ntool {}\nselected-in {}\n", kept.shown, writeCamera(kept.camera),
                        static_cast<int>(kept.gizmoTool), kept.selection.capsule);
    for (const std::string& node : kept.selection.nodes) {
        text += std::format("selected {}\n", node);
    }
    return text + std::format("light {}\nshows {:d} {:d} {:d} {:d} {:d}\nautosave {:d}\n{} {}\n",
                              writeLight(kept.view.light), kept.view.showGrid, kept.view.showCameraInset,
                              kept.view.showColliders, kept.view.showAllColliders, kept.view.showBones,
                              kept.view.autoSaveGraphs, kept.view.inScripts ? "scripts" : "assets", kept.view.folder);
}

std::optional<KeptEditor> readKeptEditor(std::string_view text, std::string_view start) {
    KeptEditor kept;
    bool isStart = false;
    for (const auto part : std::views::split(text, '\n')) {
        std::istringstream line{std::string{std::string_view{part}}};
        line.imbue(std::locale::classic());
        std::string key;
        line >> key;
        if (key == "start") {
            isStart = restOf(line) == start;
        } else {
            readLine(kept, key, line);
        }
    }
    return isStart ? std::optional{std::move(kept)} : std::nullopt;
}

bool keepExisting(KeptEditor& kept, const std::filesystem::path& assets) {
    const auto isGone = [&](const std::string& path) {
        std::error_code error;
        return !std::filesystem::is_regular_file(assets / path, error);
    };
    if (isGone(kept.scene)) {
        kept.scene.clear();
    }
    std::erase_if(kept.actors, isGone);
    return !kept.scene.empty() || !kept.actors.empty();
}

void KeptEditorWriter::follow(std::filesystem::path file, std::string start) {
    _file = std::move(file);
    _start = std::move(start);
}

void KeptEditorWriter::update(const KeptEditor& kept, Clock::time_point now) {
    if (now >= _next) {
        _next = now + std::chrono::milliseconds{500};
        flush(kept);
    }
}

void KeptEditorWriter::flush(const KeptEditor& kept) {
    if (_file.empty()) {
        return;
    }
    std::string text = writeKeptEditor(kept, _start);
    if (text == _written) {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(_file.parent_path(), error);
    std::ofstream{_file, std::ios::binary | std::ios::trunc} << text;
    _written = std::move(text);
}

}  // namespace aylo::editor::scene
