/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SceneActions
*/

#include "SceneActions.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "MissingPlugins.hpp"
#include "Panels.hpp"
#include "aylo/ecs/change/Mut.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Disabled.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/type/TypeTraits.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/Bones.hpp"
#include "editor/scene/Instance.hpp"
#include "editor/scene/NodeCopy.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/Picking.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/ComponentValues.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"

namespace aylo::editor::panels {

namespace {
namespace capsule = plugins::capsule;
namespace transform = plugins::transform;
using Selected = std::optional<std::vector<std::uint32_t>>;

/// @return The node at @p index.
const capsule::CapsuleNode& nodeAt(const capsule::Capsule& capsule, std::uint32_t index) {
    return *std::next(capsule.getNodes().begin(), index);
}

/// @return The name of node @p index of @p capsule, for a step of the history: the file's name for the root.
std::string nameOf(const capsule::Capsule& capsule, std::uint32_t index) {
    if (index == 0 || index >= capsule.getNodes().size()) {
        return std::filesystem::path{capsule.getPath()}.stem().string();
    }
    return nodeAt(capsule, index).name;
}

/// @return "<verb> 'name'" for one of @p nodes, "<verb> N nodes" for several.
std::string labelOf(const capsule::Capsule& capsule, std::string_view verb, const std::vector<std::uint32_t>& nodes) {
    return nodes.size() == 1 ? std::format("{} '{}'", verb, nameOf(capsule, nodes.front()))
                             : std::format("{} {} nodes", verb, nodes.size());
}

/// @return Where the Scene camera looks, in the 2D and in the 3D world.
scene::Placement cameraPlace(const EditorState& state) {
    const scene::SceneCamera& camera = state.getEditCamera();
    return placeInRoot(state, {.at2D = camera.center, .at3D = camera.pivot});
}

/// @return The capsules of the world; null: the game has none.
ecs::Mut<capsule::Capsules> capsulesOf(const EditorState& state) {
    return state.world->getResources().getMut<capsule::Capsules>();
}

/// @brief Has the asset plugins load what the nodes just made name.
void loadAssets(const EditorState& state) {
    if (const auto* capsules = state.world->getResources().get<capsule::Capsules>()) {
        capsule::loadNamedAssets(*capsules, state.world->getResources());
    }
}

/// @brief Moves @p node, last under its parent, to @p place of @p copy.
/// @return The node, numbered again.
std::uint32_t takePlace(capsule::Capsule& copy, const ecs::Components& components, std::uint32_t node,
                        const TreePlace& place) {
    if (!place.before) {
        return node;
    }
    scene::TreeCopy moved = scene::editTree(
        copy, components, {.moved = scene::NodeMove{.nodes = {node}, .parent = place.parent, .before = place.before}});
    copy = std::move(moved.capsule);
    return moved.numbered.at(node).value_or(0);
}

/// @brief Starts renaming the node selected, just made.
void renameMade(EditorState& state, bool made) {
    if (made) {
        startRename(state);
    }
}

/// @return The pose of @p root, or, when it has none and is shown alone, of the anchor it is under; null: neither.
template <typename Global>
const Global* rootPoseOf(const EditorState& state, std::optional<ecs::Entity> root) {
    const ecs::Components& components = state.world->getComponents();
    const Global* pose = root ? components.get<Global>(*root) : nullptr;
    return pose == nullptr && state.prefab ? components.get<Global>(state.prefab->anchor) : pose;
}

/// @brief Adds an instance of the capsule @p path to @p current, the capsule edited.
void placeCapsule(EditorState& state, const capsule::Capsule& current, const std::string& path, const TreePlace& place,
                  const scene::Placement& where) {
    if (path == current.getPath()) {
        state.refuse(std::format("'{}' cannot hold an instance of itself", path));
        return;
    }
    auto capsules = capsulesOf(state);
    ecs::Components& components = state.world->getComponents();
    changeScene(state, std::format("Place '{}'", std::filesystem::path{path}.stem().string()),
                [&](capsule::Capsule& copy) -> Selected {
                    const std::uint32_t added =
                        scene::placeInstance(copy, *capsules, components, place.parent, path, where);
                    return std::vector{takePlace(copy, components, added, place)};
                });
}

/// @brief Gives the material @p path to node @p node of @p current, the capsule edited.
void giveMaterial(EditorState& state, const capsule::Capsule& current, const std::string& path, std::uint32_t node) {
    auto capsules = capsulesOf(state);
    ecs::Components& components = state.world->getComponents();
    const std::string name = std::filesystem::path{path}.stem().string();
    changeScene(state, std::format("Give '{}' the material '{}'", nameOf(current, node), name),
                [&](capsule::Capsule& copy) -> Selected {
                    // An instance has the renderer of its capsule: its own copy takes the material.
                    capsule::CapsuleNode& model = copy.editNode(node);
                    if (const auto renderer = components.find(ecs::TypeTraits<plugins::mesh::MeshRenderer>::kName);
                        renderer && !model.values.has(*renderer)) {
                        if (const auto inherited = scene::inheritedValue(*capsules, model, *renderer)) {
                            model.values.set(components, *renderer, *inherited);
                        }
                    }
                    if (!scene::setMaterial(model, components, *capsules, path)) {
                        state.refuse(
                            std::format("'{}' is not a model: drop a material on a node with an "
                                        "aylo.MeshRenderer",
                                        nameOf(copy, node)));
                        return std::nullopt;
                    }
                    return std::vector{node};
                });
    loadAssets(state);
}
/// @brief How replaceCapsule() ended.
struct ReplacedCapsule {
    bool waiting{false};                 ///< The file is not written: the capsule had changes not saved.
    std::optional<std::string> failure;  ///< Why the file could not be written.
};

/// @brief Puts @p changed in place of the capsule @p id, one the scene instances, as the step @p label of its own
/// history, and writes its file, unless it already had changes not saved: they wait for a Save together.
ReplacedCapsule replaceCapsule(EditorState& state, capsule::CapsuleId id, capsule::Capsule changed,
                               const std::string& label) {
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    const ecs::Components& components = state.world->getComponents();
    ReplacedCapsule replaced{.waiting = std::ranges::find(state.unsaved, id) != state.unsaved.end()};
    // What an undo in its tab goes back to.
    static_cast<void>(state.history.endStep(*capsules->find(id), components));
    if (!replaced.waiting) {
        state.history.markSaved(id);
    }
    scene::commit(*state.world, std::move(changed));
    state.history.changed(id, label, ++state.editClock);
    static_cast<void>(state.history.endStep(*capsules->find(id), components));
    state.keptChanged = true;
    if (!replaced.waiting) {
        replaced.failure = scene::save(*state.world, id, state.assets);
        if (replaced.failure) {
            state.unsaved.push_back(id);
        } else {
            state.history.markSaved(id);
        }
    }
    return replaced;
}

}  // namespace

scene::Placement placeInRoot(const EditorState& state, const scene::Placement& world) {
    const capsule::Capsule* capsule = editedCapsule(state);
    const std::optional<ecs::Entity> root = capsule != nullptr ? scene::rootOf(*state.world, *capsule) : std::nullopt;
    scene::Placement place = world;
    if (const auto* pose = rootPoseOf<transform::GlobalTransform2D>(state, root); pose != nullptr && place.at2D) {
        place.at2D = transform::toLocal(*pose, transform::GlobalTransform2D{.position = *place.at2D}).position;
    }
    if (const auto* pose = rootPoseOf<transform::GlobalTransform3D>(state, root); pose != nullptr && place.at3D) {
        place.at3D = transform::toLocal(*pose, transform::GlobalTransform3D{.position = *place.at3D}).position;
    }
    return place;
}

void selectEntity(EditorState& state, std::optional<ecs::Entity> entity) {
    state.inspectNoAsset();
    if (state.play.isPlaying()) {
        state.selected = entity.value_or(ecs::Entity{});
        return;
    }
    const capsule::Capsule* edited = editedCapsule(state);
    if (edited == nullptr) {
        return;
    }
    const auto* capsules = std::as_const(*state.world).getResources().get<capsule::Capsules>();
    const std::optional<scene::PickedNode> picked =
        entity ? scene::pickedNodeOf(*state.world, *capsules, *edited, *entity) : std::nullopt;
    if (!picked) {
        state.selectNodes({});
    } else if (!picked->path.empty() && state.getSelectedNodes() == std::vector{picked->node}) {
        state.selectInner(picked->node, picked->path);
    } else {
        state.selectNodes(std::array{picked->node});
    }
}

const capsule::Capsule* editedCapsule(const EditorState& state) {
    const auto edited = state.getEdited();
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    if (state.play.isPlaying() || !edited || capsules == nullptr) {
        return nullptr;
    }
    return capsules->find(*edited);
}

bool changeScene(EditorState& state, const std::string& label,
                 const std::function<Selected(capsule::Capsule& copy)>& change) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return false;
    }
    try {
        const ecs::Components& components = state.world->getComponents();
        capsule::Capsule copy = scene::cloneCapsule(*current, components);
        const Selected selected = change(copy);
        if (!selected) {
            return false;
        }
        // Numbered depth first, the order the tree is shown and written in.
        scene::TreeCopy ordered = scene::editTree(copy, components, {});
        std::vector<std::uint32_t> nodes;
        for (const std::uint32_t node : *selected) {
            nodes.push_back(ordered.numbered.at(node).value_or(0));
        }
        scene::commit(*state.world, std::move(ordered.capsule));
        state.selectNodes(nodes);  // after the commit: the selection belongs to the new version
        state.inspectNoAsset();
        state.markEditedUnsaved(label);
        return true;
    } catch (const capsule::exceptions::CapsuleException& error) {
        state.refuse(error.what());
        return false;
    }
}

void createEmpty(EditorState& state, std::uint32_t parent) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return;
    }
    renameMade(state, changeScene(state, std::format("Add a node to '{}'", nameOf(*current, parent)),
                                  [&](capsule::Capsule& copy) -> Selected {
                                      ecs::Components& components = state.world->getComponents();
                                      const std::uint32_t added = scene::addChild(copy, parent, "Node");
                                      capsule::CapsuleNode& node = copy.editNode(added);
                                      node.side = parent == 0 ? ecs::Side::kBoth : nodeAt(copy, parent).side;
                                      if (scene::isUiNode(nodeAt(copy, parent), components)) {
                                          return std::vector{added};  // laid out: its UiNode is the user's to add
                                      }
                                      if (state.getEditCamera().mode == scene::SceneMode::k3D) {
                                          node.values.set(components, transform::Transform3D{});
                                      } else {
                                          node.values.set(components, transform::Transform2D{});
                                      }
                                      return std::vector{added};
                                  }));
}

void createObject(EditorState& state, const scene::ObjectTemplate& object, std::uint32_t parent) {
    auto capsules = capsulesOf(state);
    const capsule::Capsule* current = editedCapsule(state);
    if (!capsules || current == nullptr) {
        return;
    }
    if (const std::vector<std::string> plugins = scene::findMissingPlugins(object, state.world->getComponents());
        !plugins.empty()) {
        addPlugins(state, plugins, object.name,
                   [capsule = std::string{current->getPath()}, path = current->getNodePath(parent),
                    // The templates are the program's own: they outlive any App.
                    made = &object](EditorState& next) {
                       if (const capsule::Capsule* opened = editedCapsule(next);
                           opened != nullptr && opened->getPath() == capsule) {
                           next.objectAssets = scene::findObjectAssets(next.assets);
                           createObject(next, *made, opened->findNode(path).value_or(0));
                       }
                   });
        return;
    }
    renameMade(state,
               changeScene(state, std::format("Create '{}'", object.name), [&](capsule::Capsule& copy) -> Selected {
                   ecs::Components& components = state.world->getComponents();
                   const capsule::Capsule made = scene::makeObject(object, components, *capsules, state.objectAssets);
                   const std::uint32_t under = object.world == scene::ObjectWorld::kUi
                                                   ? scene::findCanvas(copy, components, *capsules, parent)
                                                   : parent;
                   std::vector<std::uint32_t> added = scene::pasteNodes(copy, components, made, under);
                   if (under == 0) {
                       scene::moveNode(copy.editNode(added.front()), components, cameraPlace(state));
                   }
                   return added;
               }));
    loadAssets(state);
}

void placeAsset(EditorState& state, const std::string& path, const TreePlace& place, const scene::Placement& where,
                scene::ObjectWorld world) {
    const capsule::Capsule* current = editedCapsule(state);
    auto capsules = capsulesOf(state);
    if (current == nullptr || !capsules) {
        return;
    }
    ecs::Components& components = state.world->getComponents();
    const std::string name = std::filesystem::path{path}.stem().string();
    const scene::Placement at = where.at2D || where.at3D || place.parent != 0 ? where : cameraPlace(state);
    if (capsule::format::isCapsuleFile(path)) {
        placeCapsule(state, *current, path, place, where);
        return;
    }
    if (std::filesystem::path{path}.extension() == ".material") {
        giveMaterial(state, *current, path, place.parent);
        return;
    }
    if (scene::isUiNode(nodeAt(*current, place.parent), components)) {
        world = scene::ObjectWorld::kUi;
    }
    if (const std::vector<std::string> plugins = scene::findMissingPlugins(path, components, world); !plugins.empty()) {
        // By their paths: the reload reads the capsule again.
        const auto pathAt = [&](std::uint32_t node) { return current->getNodePath(node); };
        addPlugins(state, plugins, std::filesystem::path{path}.filename().string(),
                   [capsule = std::string{current->getPath()}, parent = pathAt(place.parent),
                    before = place.before ? std::optional{pathAt(*place.before)} : std::nullopt, path = path, where,
                    world](EditorState& next) {
                       const capsule::Capsule* opened = editedCapsule(next);
                       if (opened == nullptr || opened->getPath() != capsule) {
                           return;
                       }
                       const TreePlace again{.parent = opened->findNode(parent).value_or(0),
                                             .before = before ? opened->findNode(*before) : std::nullopt};
                       placeAsset(next, path, again, where, world);
                   });
        return;
    }
    std::expected<scene::AssetObject, std::string> made = scene::makeAssetObject(path, components, *capsules, world);
    if (!made) {
        state.refuse(std::move(made.error()));
        return;
    }
    if (world == scene::ObjectWorld::k3D && made->world == scene::ObjectWorld::k2D) {
        state.refuse(std::format("'{}' is drawn in the 2D world: switch the Scene panel to 2D to place it", path));
        return;
    }
    changeScene(state, std::format("Place '{}'", name), [&](capsule::Capsule& copy) -> Selected {
        const std::uint32_t added = scene::pasteNodes(copy, components, made->nodes, place.parent).front();
        scene::moveNode(copy.editNode(added), components, at);
        return std::vector{takePlace(copy, components, added, place)};
    });
    loadAssets(state);
}

void exposeBone(EditorState& state, const std::uint32_t node, const std::string& bone, const bool exposed) {
    const core::asset::AssetId id = anim::chooseBone(*state.world, bone);
    ecs::Components& components = state.world->getComponents();
    const auto* capsules = std::as_const(*state.world).getResources().get<capsule::Capsules>();
    changeScene(state, std::format("{} '{}'", exposed ? "Expose" : "Stop exposing", bone),
                [&](capsule::Capsule& copy) -> Selected {
                    const auto* animator =
                        scene::valueOf<plugins::animation::Animator>(*capsules, nodeAt(copy, node), components);
                    if (animator == nullptr) {
                        return std::nullopt;
                    }
                    plugins::animation::Animator changed = *animator;
                    std::erase(changed.exposedBones, id);
                    if (exposed) {
                        changed.exposedBones.push_back(id);
                    }
                    copy.editNode(node).values.set(components, changed);
                    return std::vector{node};
                });
}

void startRename(EditorState& state) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr || !state.selectedNode || *state.selectedNode == 0 ||
        *state.selectedNode >= current->getNodes().size()) {
        return;
    }
    const std::string& name = nodeAt(*current, *state.selectedNode).name;
    state.renaming = NodeRename{.node = *state.selectedNode};
    std::ranges::copy(name.substr(0, state.renaming->text.size() - 1), state.renaming->text.begin());
}

void renameNode(EditorState& state, std::uint32_t node, const std::string& name) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr || node == 0 || node >= current->getNodes().size() || nodeAt(*current, node).name == name) {
        return;
    }
    if (!scene::isValidNodeName(name)) {
        state.refuse(std::format("'{}' cannot name a node: a name is not empty and has no '/'", name));
        return;
    }
    const std::string before = nodeAt(*current, node).name;
    changeScene(state, std::format("Rename '{}' to '{}'", before, name), [&](capsule::Capsule& copy) -> Selected {
        if (!scene::renameNode(copy, node, name)) {
            state.refuse(std::format("Another node next to '{}' is named '{}'", before, name));
            return std::nullopt;
        }
        return std::vector{node};
    });
}

void moveNodes(EditorState& state, const std::vector<std::uint32_t>& nodes, const TreePlace& place) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return;
    }
    std::vector<std::uint32_t> moved = scene::topmostNodes(*current, nodes);
    std::ranges::sort(moved);  // in the order of the tree, whatever the order of the clicks
    if (moved.empty()) {
        return;
    }
    if (std::ranges::any_of(moved,
                            [&](std::uint32_t node) { return scene::isInSubtree(*current, place.parent, node); })) {
        state.refuse("A node cannot move inside itself");
        return;
    }
    const std::string label =
        std::format("{} to '{}'", labelOf(*current, "Move", moved), nameOf(*current, place.parent));
    changeScene(state, label, [&](capsule::Capsule& copy) -> Selected {
        scene::TreeCopy edited =
            scene::editTree(copy, state.world->getComponents(),
                            {.moved = scene::NodeMove{.nodes = moved, .parent = place.parent, .before = place.before}});
        std::vector<std::uint32_t> selected;
        for (const std::uint32_t node : moved) {
            selected.push_back(edited.numbered.at(node).value_or(0));
            scene::keepPose(edited.capsule, selected.back(), copy, node, state.world->getComponents());
        }
        copy = std::move(edited.capsule);
        return selected;
    });
}

bool copySelection(EditorState& state) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return false;
    }
    const std::vector<std::uint32_t> nodes = scene::topmostNodes(*current, state.getSelectedNodes());
    if (nodes.empty()) {
        return false;
    }
    state.copied = scene::copyNodes(*current, state.world->getComponents(), nodes);
    state.status = labelOf(*current, "Copied", nodes);
    return true;
}

void cutSelection(EditorState& state) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr || !copySelection(state)) {
        return;
    }
    const std::vector<std::uint32_t> nodes = scene::topmostNodes(*current, state.getSelectedNodes());
    changeScene(state, labelOf(*current, "Cut", nodes), [&](capsule::Capsule& copy) -> Selected {
        copy = scene::copyCapsule(copy, state.world->getComponents(), {.removed = nodes});
        return std::vector{0U};
    });
}

void pasteCopied(EditorState& state, std::optional<std::uint32_t> parent) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr || !state.copied) {
        return;
    }
    const std::uint32_t selected = state.selectedNode.value_or(0);
    const bool beside = selected != 0 && selected < current->getNodes().size();
    const std::uint32_t under = parent.value_or(beside ? nodeAt(*current, selected).parent : 0U);
    const std::size_t count = scene::childrenOf(*state.copied, 0).size();
    const std::string label =
        count == 1 ? std::format("Paste '{}'", nameOf(*state.copied, 1)) : std::format("Paste {} nodes", count);
    changeScene(state, label, [&](capsule::Capsule& copy) -> Selected {
        return scene::pasteNodes(copy, state.world->getComponents(), *state.copied, under);
    });
}

void duplicateSelection(EditorState& state) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return;
    }
    const std::vector<std::uint32_t> nodes = scene::topmostNodes(*current, state.getSelectedNodes());
    if (nodes.empty()) {
        return;
    }
    changeScene(state, labelOf(*current, "Duplicate", nodes), [&](capsule::Capsule& copy) -> Selected {
        return scene::duplicateNodes(copy, state.world->getComponents(), nodes);
    });
}

void deleteSelection(EditorState& state) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return;
    }
    const std::vector<std::uint32_t> nodes = scene::topmostNodes(*current, state.getSelectedNodes());
    if (nodes.empty()) {
        return;
    }
    changeScene(state, labelOf(*current, "Delete", nodes), [&](capsule::Capsule& copy) -> Selected {
        copy = scene::copyCapsule(copy, state.world->getComponents(), {.removed = nodes});
        return std::vector{0U};
    });
}

bool saveAsCapsule(EditorState& state, std::uint32_t node, const std::string& path) {
    const capsule::Capsule* current = editedCapsule(state);
    auto capsules = capsulesOf(state);
    if (current == nullptr || !capsules) {
        return false;
    }
    if (!capsule::format::isCapsuleFile(path)) {
        state.refuse(std::format("'{}' is not a capsule file: name it .scene, .actor or .capsule", path));
        return false;
    }
    if (path == current->getPath()) {
        state.refuse(std::format("'{}' cannot hold an instance of itself", path));
        return false;
    }
    const std::string label = std::format("Save '{}' as '{}'", nameOf(*current, node), path);
    std::size_t lost = 0;
    const bool saved = changeScene(state, label, [&](capsule::Capsule& copy) -> Selected {
        scene::ExtractedNode extracted = scene::extractNode(copy, state.world->getComponents(), node, path);
        const capsule::CapsuleId id = extracted.file.getId();
        std::error_code error;
        std::filesystem::create_directories((state.assets / path).parent_path(), error);
        scene::commit(*state.world, std::move(extracted.file));  // what instances the file replaced follows
        if (std::optional<std::string> failure = scene::save(*state.world, id, state.assets)) {
            state.refuse(std::move(*failure));
            return std::nullopt;
        }
        state.history.forget(id);  // the undo of what the file was before would not be of this capsule
        std::erase(state.unsaved, id);
        lost = extracted.lostReferences;
        copy = std::move(extracted.scene);
        return std::vector{extracted.node};
    });
    if (!saved) {
        return false;
    }
    state.status = std::format("Saved {}", path);
    if (lost > 0 && state.console) {
        state.console->addLine(std::format(
            "[editor] warning: {} entity field(s) named a node on the other side of {}: a capsule only names its own "
            "nodes, so they are empty now",
            lost, path));
    }
    return true;
}

void applyToCapsule(EditorState& state, std::uint32_t node, const std::vector<ecs::ComponentId>& components) {
    const capsule::Capsule* current = editedCapsule(state);
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    if (current == nullptr || capsules == nullptr || node >= current->getNodes().size()) {
        return;
    }
    const capsule::CapsuleNode& instance = nodeAt(*current, node);
    const capsule::Capsule* source = scene::instancedBy(*capsules, instance);
    if (source == nullptr) {
        return;
    }
    std::vector<ecs::ComponentId> applied;
    std::string refused;
    for (const ecs::ComponentId component : components) {
        if (std::optional<std::string> why = scene::whyNotApplied(*current, instance, component)) {
            refused = std::format("Not applied: {}", *why);
        } else {
            applied.push_back(component);
        }
    }
    if (applied.empty()) {
        state.refuse(refused);
        return;
    }
    const ecs::Components& registered = state.world->getComponents();
    const capsule::CapsuleId id = source->getId();
    const std::string path{source->getPath()};
    const ReplacedCapsule replaced =
        replaceCapsule(state, id, scene::applyChanges(*capsules, instance, registered, applied),
                       std::format("Apply '{}' to {}", nameOf(*current, node), path));
    revertToCapsule(state, node, applied);
    if (replaced.failure) {
        state.refuse(*replaced.failure);
    } else if (!refused.empty()) {
        state.refuse(refused);
    } else {
        state.status = std::format("Applied to {}{}", path, replaced.waiting ? " (not saved)" : "");
    }
}

void setActiveInCapsule(EditorState& state, capsule::CapsuleId id, std::uint32_t node, bool active) {
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    const capsule::Capsule* source = capsules != nullptr ? capsules->find(id) : nullptr;
    const ecs::Components& components = state.world->getComponents();
    const auto disabled = components.find(ecs::TypeTraits<ecs::Disabled>::kName);
    state.activeChange.reset();
    if (source == nullptr || !disabled || node >= source->getNodes().size() ||
        nodeAt(*source, node).values.has(*disabled) != active) {
        return;  // gone, or as asked already
    }
    capsule::Capsule changed = scene::cloneCapsule(*source, components);
    capsule::ComponentValues& values = changed.editNode(node).values;
    if (active) {
        static_cast<void>(values.remove(*disabled));
    } else {
        values.set(components, *disabled, {});
    }
    const std::string path{source->getPath()};
    const std::string name = node == 0 ? std::filesystem::path{path}.stem().string() : nameOf(*source, node);
    const ReplacedCapsule replaced =
        replaceCapsule(state, id, std::move(changed), std::format("Switch '{}' {}", name, active ? "on" : "off"));
    if (replaced.failure) {
        state.refuse(*replaced.failure);
    } else {
        state.status = std::format("Applied to {}{}", path, replaced.waiting ? " (not saved)" : "");
    }
}

void revertToCapsule(EditorState& state, std::uint32_t node, const std::vector<ecs::ComponentId>& components) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr || node >= current->getNodes().size()) {
        return;
    }
    changeScene(state, std::format("Revert '{}' to its capsule", nameOf(*current, node)),
                [&](capsule::Capsule& copy) -> Selected {
                    bool removed = false;
                    for (const ecs::ComponentId component : components) {
                        removed = copy.editNode(node).values.remove(component) || removed;
                    }
                    return removed ? Selected{std::vector{node}} : std::nullopt;
                });
}

std::string freeCapsulePath(const EditorState& state, const std::string& folder, std::string_view node) {
    const std::string stem = folder.empty() ? std::string{node} : std::format("{}/{}", folder, node);
    std::string path = stem + ".capsule";
    std::error_code error;
    for (int suffix = 2; std::filesystem::exists(state.assets / path, error); ++suffix) {
        path = std::format("{}{}.capsule", stem, suffix);
    }
    return path;
}

}  // namespace aylo::editor::panels
