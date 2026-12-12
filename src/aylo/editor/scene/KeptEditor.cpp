/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** KeptEditor
*/

#include "editor/scene/KeptEditor.hpp"

#include <cstdint>
#include <format>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"

namespace aylo::editor::scene {
namespace capsule = plugins::capsule;

KeptSelection keepSelection(const capsule::Capsule& capsule, std::span<const std::uint32_t> nodes) {
    KeptSelection kept{.capsule = std::string{capsule.getPath()}, .nodes = {}};
    for (const std::uint32_t node : nodes) {
        if (node < capsule.getNodes().size()) {
            kept.nodes.push_back(capsule.getNodePath(node));
        }
    }
    if (kept.nodes.empty()) {
        kept.capsule.clear();
    }
    return kept;
}

std::vector<std::uint32_t> findSelection(const capsule::Capsule& capsule, const KeptSelection& selection,
                                         std::vector<std::string>& missing) {
    std::vector<std::uint32_t> nodes;
    for (const std::string& path : selection.nodes) {
        if (const std::optional<std::uint32_t> node = capsule.findNode(path)) {
            nodes.push_back(*node);
        } else {
            missing.push_back(path);
        }
    }
    return nodes;
}

KeptCapsule keepCapsule(const capsule::Capsule& capsule, const ecs::Components& components,
                        const capsule::Capsules& capsules) {
    return KeptCapsule{.path = std::string{capsule.getPath()},
                       .text = capsule::format::writeCapsule(capsule, components, capsules)};
}

RestoredCapsules restoreCapsules(std::span<const KeptCapsule> kept, const ecs::Components& components,
                                 capsule::Capsules& capsules) {
    std::set<std::string> failed;
    RestoredCapsules result;
    for (int pass = 0; pass < 2; ++pass) {
        for (const KeptCapsule& one : kept) {
            if (failed.contains(one.path)) {
                continue;
            }
            try {
                capsules.define(capsule::format::readCapsule(one.path, one.text, components, capsules));
            } catch (const capsule::exceptions::CapsuleException& error) {
                failed.insert(one.path);
                result.errors.push_back(std::format("Dropped the unsaved changes of {}: {}", one.path, error.what()));
            }
        }
    }
    for (const KeptCapsule& one : kept) {
        if (!failed.contains(one.path)) {
            result.restored.push_back(one.path);
        }
    }
    return result;
}

}  // namespace aylo::editor::scene
