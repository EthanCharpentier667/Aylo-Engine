/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsWorldJoints
*/

#include <cstddef>

#include "aylo/ecs/entity/Entity.hpp"
#include "plugins/physics/Joint.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/detail/JointStore.hpp"
#include "plugins/physics/detail/WorldImpl.hpp"

namespace aylo::plugins::physics {

std::size_t PhysicsWorld::getJointCount() const noexcept { return _impl->joints.count(); }

void PhysicsWorld::beginJointPass() noexcept { _impl->joints.beginPass(); }

bool PhysicsWorld::setJoint(ecs::Entity owner, const Joint& joint) {
    return _impl->setJoint(owner, joint.connected, detail::makeJointSpec(joint, _impl->unitsPerMeter),
                           /*spatial=*/false);
}

bool PhysicsWorld::setJoint3D(ecs::Entity owner, const Joint3D& joint) {
    return _impl->setJoint(owner, joint.connected, detail::makeJointSpec3D(joint), /*spatial=*/true);
}

void PhysicsWorld::endJointPass() { _impl->joints.endPass(_impl->system, _impl->contacts); }

}  // namespace aylo::plugins::physics
