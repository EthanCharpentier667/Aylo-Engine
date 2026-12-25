/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ChildColliders
*/

#pragma once

#include <algorithm>
#include <optional>
#include <ranges>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderPart.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"

namespace aylo::plugins::physics::detail {

/// @brief The 2D family: what its colliders and transforms are. A Collider3D wins over a Collider.
struct Flat {
    using Local = transform::Transform2D;
    using Global = transform::GlobalTransform2D;
    using Part = ColliderPart;
    /// @brief The children that may be part of a body.
    using Children = ecs::Query<const Collider, const transform::Transform2D, const ecs::Parent,
                                ecs::Without<RigidBody>, ecs::Without<Collider3D>, ecs::Enabled>;
    /// @brief Everything that can be between a child and its body.
    using Links = ecs::Query<const transform::Transform2D, ecs::Optional<const ecs::Parent>,
                             ecs::Optional<const RigidBody>, ecs::Optional<const Collider>, ecs::Without<Collider3D>>;
};

/// @brief The 3D family.
struct Spatial {
    using Local = transform::Transform3D;
    using Global = transform::GlobalTransform3D;
    using Part = ColliderPart3D;
    /// @brief The children that may be part of a body.
    using Children = ecs::Query<const Collider3D, const transform::Transform3D, const ecs::Parent,
                                ecs::Without<RigidBody>, ecs::Enabled>;
    /// @brief Everything that can be between a child and its body.
    using Links = ecs::Query<const transform::Transform3D, ecs::Optional<const ecs::Parent>,
                             ecs::Optional<const RigidBody>, ecs::Optional<const Collider3D>>;
};

/// @brief The children merged into the bodies above them, this tick: a child with a collider and no RigidBody is part
/// of the nearest entity above it that has a RigidBody, when that one has a collider of the same family.
/// @details Without such an entity, a child has a body of its own, as any collider. Free while no collider has a
/// parent.
template <typename Family>
class ChildColliders {
  public:
    using Part = Family::Part;
    using Links = Family::Links;

    ChildColliders(Family::Children& children, Links& links) {
        for (auto [entity, collider, local, parent] : children) {
            if (const std::optional<Found> found = findBody(entity, local, parent.entity, links)) {
                _parts[found->body].push_back(Part{.entity = entity, .collider = collider, .pose = found->pose});
                _merged.insert(entity);
            }
        }
        for (auto& [body, parts] : _parts) {
            // The order of a query changes with the components of the entities; a body must not be rebuilt for it.
            std::ranges::sort(parts, {}, [](const Part& part) { return part.entity.getBits(); });
        }
    }

    /// @return Whether the entity's collider is part of another entity's body.
    [[nodiscard]] bool isPart(ecs::Entity entity) const { return _merged.contains(entity); }
    /// @return The children merged into the entity's body.
    [[nodiscard]] std::span<Part> partsOf(ecs::Entity entity) {
        const auto found = _parts.find(entity);
        return found == _parts.end() ? std::span<Part>{} : std::span<Part>{found->second};
    }

  private:
    /// @brief The body a child belongs to.
    struct Found {
        ecs::Entity body;    ///< The entity with the RigidBody.
        Family::Local pose;  ///< Where the child is in the axes of that body, which has no scale.
    };

    /// @return The body above a child; nothing when it has none.
    static std::optional<Found> findBody(ecs::Entity entity, const Family::Local& local, ecs::Entity parent,
                                         Links& links) {
        std::vector<const typename Family::Local*> chain{&local};
        while (parent != entity) {
            const auto link = links.get(parent);
            if (!link) {
                return std::nullopt;
            }
            const auto& [above, placed, next, body, collider] = *link;
            if (body != nullptr) {
                return collider != nullptr ? std::optional{Found{.body = above, .pose = compose(placed, chain)}}
                                           : std::nullopt;
            }
            if (next == nullptr) {
                return std::nullopt;
            }
            chain.push_back(&placed);
            parent = next->entity;
        }
        return std::nullopt;
    }

    /// @return The pose of a chain of children, the lowest first, in the axes of the body at @p top. Computed from the
    /// local poses alone, so it does not change by a rounding when the body moves.
    static Family::Local compose(const Family::Local& top, const std::vector<const typename Family::Local*>& chain) {
        typename Family::Global pose{.scale = top.scale};
        for (const typename Family::Local* const local : std::views::reverse(chain)) {
            pose = transform::combine(pose, *local);
        }
        return typename Family::Local{.position = pose.position, .rotation = pose.rotation};
    }

    std::unordered_map<ecs::Entity, std::vector<Part>> _parts;  ///< By the body's entity.
    std::unordered_set<ecs::Entity> _merged;                    ///< The children that have no body of their own.
};

}  // namespace aylo::plugins::physics::detail
