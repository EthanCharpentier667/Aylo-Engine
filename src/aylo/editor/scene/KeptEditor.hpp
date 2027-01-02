/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** KeptEditor
*/

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "editor/Export.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/Gizmo.hpp"
#include "editor/scene/Isolation.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::plugins::capsule {
class Capsules;
}  // namespace aylo::plugins::capsule

namespace aylo::ecs {
class Components;
}  // namespace aylo::ecs

namespace aylo::editor::scene {

/// @brief A capsule changed and not saved, kept as the text of its file: the text outlives the world whose component
/// ids its values used.
struct KeptCapsule {
    std::string path;  ///< The capsule's path in the assets: its id.
    std::string text;  ///< What its file would hold (plugins::capsule::format::writeCapsule()).
};

/// @brief Nodes of a capsule kept by their paths, which outlive its node indices.
struct KeptSelection {
    std::string capsule;             ///< The path of the capsule they are in; "": nothing is selected.
    std::vector<std::string> nodes;  ///< Their paths in it ("." for the root), the one the Inspector shows first.
};

/// @brief How the panels show the world, and the folder the Assets panel browses.
struct KeptView {
    EditorLight light;             ///< What lights the panels.
    bool showGrid{true};           ///< The grid of the 3D world.
    bool showCameraInset{true};    ///< What the selected camera shows, in a corner.
    bool showColliders{true};      ///< The colliders of what is selected.
    bool showAllColliders{false};  ///< Every collider.
    bool showBones{true};          ///< The bones of what is selected.
    bool autoSaveGraphs{true};     ///< Whether the Animator panel saves by itself.
    bool inScripts{false};         ///< Whether the Assets panel browses the scripts, not the assets.
    std::string folder;            ///< The folder it shows there; "": the root.

    [[nodiscard]] bool operator==(const KeptView& other) const = default;
};

/// @brief What the editor was editing, kept in the EditorSession so a rebuild of the App (a reload, `project.luau`
/// saved) opens it again: the scene, the actor tabs, the unsaved capsules, the selection and the Scene camera. But for
/// the unsaved capsules, it is written in a file too (KeptEditorFile.hpp), for the next run of the editor.
struct KeptEditor {
    std::string scene;                      ///< The path of the scene open; "": none.
    std::vector<std::string> actors;        ///< The paths of the actors open, one tab each, in order.
    std::string shown;                      ///< The actor shown alone (prefab mode); "": the scene is edited.
    std::vector<KeptCapsule> unsaved;       ///< The capsules changed since they were saved.
    KeptSelection selection;                ///< The nodes selected.
    SceneCamera camera;                     ///< The Scene panel's camera.
    GizmoTool gizmoTool{GizmoTool::kMove};  ///< The Scene panel's tool.
    std::unordered_map<plugins::capsule::CapsuleId, ActorView> views;  ///< What each actor open is seen through.
    KeptView view;                                                     ///< How the panels show it.
};

/// @return @p nodes of @p capsule by their paths; the nodes it does not have are left out.
[[nodiscard]] AYLO_EDITOR_API KeptSelection keepSelection(const plugins::capsule::Capsule& capsule,
                                                          std::span<const std::uint32_t> nodes);

/// @return The nodes of @p capsule that @p selection names, in its order; the path of each node it no longer has goes
/// to @p missing.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::uint32_t> findSelection(const plugins::capsule::Capsule& capsule,
                                                                       const KeptSelection& selection,
                                                                       std::vector<std::string>& missing);

/// @return @p capsule as the text of its file.
[[nodiscard]] AYLO_EDITOR_API KeptCapsule keepCapsule(const plugins::capsule::Capsule& capsule,
                                                      const ecs::Components& components,
                                                      const plugins::capsule::Capsules& capsules);

/// @brief What restoreCapsules() read back.
struct RestoredCapsules {
    std::vector<std::string> restored;  ///< The paths of the capsules defined from their kept text.
    std::vector<std::string> errors;    ///< Why each other one was dropped, naming it.
};

/// @brief Reads @p kept back into @p capsules (Capsules::define()), each replacing what its file gave. They are read
/// twice, so one instancing another kept capsule starts from that one's kept values. One that cannot be read (a
/// component no longer declared...) keeps what its file gave.
AYLO_EDITOR_API RestoredCapsules restoreCapsules(std::span<const KeptCapsule> kept, const ecs::Components& components,
                                                 plugins::capsule::Capsules& capsules);

}  // namespace aylo::editor::scene
