/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ContactCollector
*/

#include "plugins/physics/detail/ContactCollector.hpp"

#include <Jolt/Jolt.h>  // IWYU pragma: keep
#include <Jolt/Math/Real.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "plugins/physics/detail/CompoundBodies.hpp"

namespace aylo::plugins::physics::detail {
namespace {
constexpr std::uint32_t kHalfBits = 32U;

/// @return One key per pair of bodies, whatever their order: the smaller id in the high half.
std::uint64_t keyOf(JPH::BodyID first, JPH::BodyID second) noexcept {
    const std::uint64_t a = first.GetIndexAndSequenceNumber();
    const std::uint64_t b = second.GetIndexAndSequenceNumber();
    return a < b ? (a << kHalfBits) | b : (b << kHalfBits) | a;
}

/// @return Whether a pair fell asleep: Jolt removed its contacts because none of its bodies is active, but they still
/// touch. When one of them is active, the contact did end, even if the other sleeps.
bool isAsleep(const JPH::BodyInterface& bodies, const std::array<JPH::BodyID, 2>& pair) {
    const auto moves = [&bodies](JPH::BodyID body) {
        return bodies.IsAdded(body) && bodies.GetMotionType(body) != JPH::EMotionType::Static;
    };
    const auto active = [&bodies](JPH::BodyID body) { return bodies.IsActive(body); };
    return std::ranges::any_of(pair, moves) && std::ranges::none_of(pair, active);
}
}  // namespace

JPH::ValidateResult ContactCollector::OnContactValidate(const JPH::Body& first, const JPH::Body& second,
                                                        JPH::RVec3Arg /*baseOffset*/,
                                                        const JPH::CollideShapeResult& /*result*/) {
    return _ignored.contains(keyOf(first.GetID(), second.GetID())) ||
                   sameGroup(first.GetUserData(), second.GetUserData())
               ? JPH::ValidateResult::RejectAllContactsForThisBodyPair
               : JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
}

namespace {
/// @brief Applies the material and the sensors of the parts that touch, which Jolt read from their bodies.
void applyParts(const ContactSide& left, const ContactSide& right, JPH::ContactSettings& settings) {
    settings.mIsSensor = left.sensor || right.sensor;
    // Jolt's own rules for two bodies.
    settings.mCombinedFriction = std::sqrt(left.friction * right.friction);
    settings.mCombinedRestitution = std::max(left.restitution, right.restitution);
}
}  // namespace

std::size_t ContactCollector::PairKeyHash::operator()(const PairKey& key) const noexcept {
    constexpr std::uint64_t kGolden = 0x9E3779B97F4A7C15U;
    return std::hash<std::uint64_t>{}((key.low * kGolden) ^ key.high);
}

void ContactCollector::OnContactAdded(const JPH::Body& first, const JPH::Body& second,
                                      const JPH::ContactManifold& manifold, JPH::ContactSettings& settings) {
    const ContactSide left = _compounds.sideOf(first, manifold.mSubShapeID1);
    const ContactSide right = _compounds.sideOf(second, manifold.mSubShapeID2);
    if (CompoundBodies::isCompound(first) || CompoundBodies::isCompound(second)) {
        applyParts(left, right, settings);
    }
    const PairKey key{.low = std::min(left.entity, right.entity), .high = std::max(left.entity, right.entity)};
    _contacts.insert_or_assign(
        JPH::SubShapeIDPair{first.GetID(), manifold.mSubShapeID1, second.GetID(), manifold.mSubShapeID2}, key);
    Pair& pair = _pairs[key];
    if (pair.asleep) {
        pair.asleep = false;  // A body woke up: the contact never ended.
        ++pair.contacts;
        return;
    }
    if (pair.contacts++ > 0) {
        return;
    }
    const bool swap = !left.sensor && right.sensor;
    const ContactSide& from = swap ? right : left;
    const ContactSide& to = swap ? left : right;
    pair.trigger = left.sensor || right.sensor;
    pair.first = from.entity;
    pair.second = to.entity;
    pair.firstBody = from.body;
    pair.secondBody = to.body;
    pair.bodies = {first.GetID(), second.GetID()};
    _events.push_back(ContactEvent{
        .kind = pair.trigger ? ContactEvent::Kind::kTriggerEntered : ContactEvent::Kind::kCollisionStarted,
        .first = pair.first,
        .second = pair.second,
        .firstBody = pair.firstBody,
        .secondBody = pair.secondBody,
        .point = manifold.GetWorldSpaceContactPointOn1(0),
        .normal = swap ? -manifold.mWorldSpaceNormal : manifold.mWorldSpaceNormal,
    });
}

void ContactCollector::OnContactPersisted(const JPH::Body& first, const JPH::Body& second,
                                          const JPH::ContactManifold& manifold, JPH::ContactSettings& settings) {
    if (CompoundBodies::isCompound(first) || CompoundBodies::isCompound(second)) {
        applyParts(_compounds.sideOf(first, manifold.mSubShapeID1), _compounds.sideOf(second, manifold.mSubShapeID2),
                   settings);
    }
}

void ContactCollector::OnContactRemoved(const JPH::SubShapeIDPair& removed) {
    const auto contact = _contacts.find(removed);
    if (contact == _contacts.end()) {
        return;  // Forgotten with a destroyed body.
    }
    const PairKey key = contact->second;
    _contacts.erase(contact);
    const auto found = _pairs.find(key);
    if (found != _pairs.end() && --found->second.contacts == 0) {
        _endings.push_back(key);  // The bodies are locked here: settle() tells an end from a body falling asleep.
    }
}

void ContactCollector::settle(const JPH::BodyInterface& bodies) {
    for (const PairKey& key : _endings) {
        const auto found = _pairs.find(key);
        if (found == _pairs.end() || found->second.contacts > 0) {
            continue;  // Forgotten with a destroyed body, or touching again within the same step.
        }
        Pair& pair = found->second;
        if (isAsleep(bodies, pair.bodies)) {
            pair.asleep = true;
            continue;
        }
        _events.push_back(ContactEvent{
            .kind = pair.trigger ? ContactEvent::Kind::kTriggerExited : ContactEvent::Kind::kCollisionEnded,
            .first = pair.first,
            .second = pair.second,
            .firstBody = pair.firstBody,
            .secondBody = pair.secondBody,
        });
        _pairs.erase(found);
    }
    _endings.clear();
}

std::vector<ContactCollector::ContactEvent> ContactCollector::take() { return std::exchange(_events, {}); }

void ContactCollector::forget(JPH::BodyID body) {
    std::erase_if(_pairs, [body](const auto& entry) {
        return std::ranges::find(entry.second.bodies, body) != entry.second.bodies.end();
    });
    std::erase_if(_contacts, [body](const auto& entry) {
        return entry.first.GetBody1ID() == body || entry.first.GetBody2ID() == body;
    });
}

void ContactCollector::ignorePair(JPH::BodyID first, JPH::BodyID second) { _ignored.insert(keyOf(first, second)); }

void ContactCollector::heedPair(JPH::BodyID first, JPH::BodyID second) {
    if (const auto found = _ignored.find(keyOf(first, second)); found != _ignored.end()) {
        _ignored.erase(found);
    }
}

bool ContactCollector::setGroup(std::uint64_t entity, std::uint64_t group) {
    if (group == 0) {
        return _groups.erase(entity) > 0;
    }
    const auto [found, added] = _groups.try_emplace(entity, group);
    if (!added && found->second == group) {
        return false;
    }
    found->second = group;
    return true;
}

bool ContactCollector::sameGroup(std::uint64_t first, std::uint64_t second) const {
    if (_groups.empty()) {
        return false;
    }
    const auto left = _groups.find(first);
    if (left == _groups.end()) {
        return false;
    }
    const auto right = _groups.find(second);
    return right != _groups.end() && left->second == right->second;
}

}  // namespace aylo::plugins::physics::detail
