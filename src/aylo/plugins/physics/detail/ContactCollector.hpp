/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ContactCollector
*/

#pragma once

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "plugins/physics/Export.hpp"
#include "plugins/physics/detail/CompoundBodies.hpp"

namespace aylo::plugins::physics::detail {

/// @brief Records the contacts Jolt reports during a step, as one start and one end per pair of colliders.
/// @details Jolt calls it during PhysicsSystem::Update(), on the thread that steps, since the world uses a
/// single-threaded job system: the callbacks fill plain containers, and the world takes the events after the step.
/// Nothing in the ECS can be touched from a callback. Jolt reports contacts per pair of sub-shapes, so each pair of
/// colliders (a body has several when children are merged into it) counts them and only reports its first and last. A
/// pair whose body is destroyed is forgotten without an end. Jolt also removes the contacts of a body that falls
/// asleep, and adds them back when it wakes up, while the bodies still touch: the end of a pair is only decided by
/// settle(), after the step, which keeps a sleeping pair silently.
class AYLO_PLUGIN_PHYSICS_API ContactCollector final : public JPH::ContactListener {
  public:
    /// @brief A contact that started or ended during the step, as Jolt reported it.
    struct ContactEvent {
        /// @brief What happened.
        enum class Kind : std::uint8_t {
            kCollisionStarted,  ///< Two solid bodies started touching.
            kCollisionEnded,    ///< They stopped.
            kTriggerEntered,    ///< A body entered a sensor.
            kTriggerExited,     ///< It left.
        };

        Kind kind = Kind::kCollisionStarted;  ///< What happened.
        std::uint64_t first = 0;              ///< Entity::getBits() of the first collider: the sensor, for a trigger.
        std::uint64_t second = 0;             ///< Entity::getBits() of the other collider.
        std::uint64_t firstBody = 0;          ///< Entity::getBits() of the first collider's body.
        std::uint64_t secondBody = 0;         ///< Entity::getBits() of the other one's.
        JPH::RVec3 point = JPH::RVec3::sZero();  ///< Where they touched, in meters; zero for an end.
        JPH::Vec3 normal = JPH::Vec3::sZero();   ///< From first to second; zero for an end.
    };

    /// @param compounds The bodies of the world made of several colliders, which outlive the collector.
    explicit ContactCollector(const CompoundBodies& compounds) : _compounds{compounds} {}
    ~ContactCollector() override = default;
    ContactCollector(const ContactCollector& other) = delete;  // Jolt keeps a pointer to it: it never moves.
    ContactCollector& operator=(const ContactCollector& other) = delete;
    ContactCollector(ContactCollector&& other) noexcept = delete;
    ContactCollector& operator=(ContactCollector&& other) noexcept = delete;

    /// @brief Jolt: two bodies are about to touch. Refuses the pairs ignorePair() named, and those of one group.
    JPH::ValidateResult OnContactValidate(const JPH::Body& first, const JPH::Body& second, JPH::RVec3Arg baseOffset,
                                          const JPH::CollideShapeResult& result) override;
    /// @brief Jolt: two sub-shapes started touching. Records a start when it is the pair's first contact.
    void OnContactAdded(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold,
                        JPH::ContactSettings& settings) override;
    /// @brief Jolt: two sub-shapes still touch. Tells it again which part is a sensor.
    void OnContactPersisted(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold,
                            JPH::ContactSettings& settings) override;
    /// @brief Jolt: two sub-shapes stopped touching. When it was the pair's last contact, settle() decides the end.
    /// @details Jolt passes only body ids, whose bodies may be gone or locked: the pair remembers its entities.
    void OnContactRemoved(const JPH::SubShapeIDPair& removed) override;

    /// @brief Decides, after a step, the pairs whose last contact Jolt removed: a pair with a sleeping moving body
    /// still touches and stays, silently; the others end.
    /// @param bodies Read without locking: call it after PhysicsSystem::Update(), never during.
    void settle(const JPH::BodyInterface& bodies);
    /// @return The events recorded since the last call, emptying them; the pairs in contact stay.
    [[nodiscard]] std::vector<ContactEvent> take();
    /// @brief Forgets the pairs of a body about to be destroyed, so they never report an end: its entity is despawned,
    /// lost its collider, or is rebuilt with a new body.
    void forget(JPH::BodyID body);
    /// @brief Keeps two bodies from touching, as long as each call is not undone by a heedPair(): two jointed bodies.
    /// @details Jolt asks again only for bodies whose contact cache is invalidated.
    void ignorePair(JPH::BodyID first, JPH::BodyID second);
    /// @brief Undoes one ignorePair() of the same bodies.
    void heedPair(JPH::BodyID first, JPH::BodyID second);
    /// @brief Puts an entity's body, now and when it is built again, in a group whose bodies never touch each other.
    /// @param entity Entity::getBits() of the entity, which its bodies hold as user data.
    /// @param group Any number but 0, which takes the entity out of its group.
    /// @return Whether the entity's group changed.
    bool setGroup(std::uint64_t entity, std::uint64_t group);
    /// @brief Takes out of their group the entities @p isGone tells.
    template <typename Predicate>
    void forgetGroups(Predicate isGone) {
        std::erase_if(_groups, [&isGone](const auto& entry) { return isGone(entry.first); });
    }

  private:
    /// @return Whether two entities are in the same group.
    [[nodiscard]] bool sameGroup(std::uint64_t first, std::uint64_t second) const;

    /// @brief Names a pair of colliders, whatever their order: the smaller Entity::getBits() first.
    struct PairKey {
        std::uint64_t low = 0;   ///< One collider's entity.
        std::uint64_t high = 0;  ///< The other's.
        [[nodiscard]] bool operator==(const PairKey& other) const = default;
    };
    /// @brief Hashes a PairKey.
    struct PairKeyHash {
        [[nodiscard]] std::size_t operator()(const PairKey& key) const noexcept;
    };

    /// @brief A pair of colliders in contact, remembered while it lasts.
    struct Pair {
        std::uint64_t first = 0;            ///< Entity::getBits() of the first collider: the sensor, for a trigger.
        std::uint64_t second = 0;           ///< Entity::getBits() of the other collider.
        std::uint64_t firstBody = 0;        ///< Entity::getBits() of the first collider's body.
        std::uint64_t secondBody = 0;       ///< Entity::getBits() of the other one's.
        std::array<JPH::BodyID, 2> bodies;  ///< Their bodies.
        bool trigger = false;               ///< One of them is a sensor: a trigger, not a collision.
        std::uint32_t contacts = 0;         ///< Sub-shape contacts between them: the pair ends when it gets back to 0.
        bool asleep = false;                ///< Its contacts were removed because a body fell asleep: they come back.
    };

    const CompoundBodies& _compounds;                            ///< The world's.
    std::vector<ContactEvent> _events;                           ///< Filled by the callbacks, emptied by take().
    std::unordered_map<PairKey, Pair, PairKeyHash> _pairs;       ///< The pairs in contact.
    std::unordered_map<JPH::SubShapeIDPair, PairKey> _contacts;  ///< The pair each sub-shape contact is part of.
    std::vector<PairKey> _endings;                    ///< Pairs whose last contact the step removed, for settle().
    std::unordered_multiset<std::uint64_t> _ignored;  ///< The pairs that never touch, once per ignorePair().
    std::unordered_map<std::uint64_t, std::uint64_t> _groups;  ///< The group of each entity that has one.
};

}  // namespace aylo::plugins::physics::detail
