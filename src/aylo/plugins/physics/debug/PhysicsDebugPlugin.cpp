/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsDebugPlugin
*/

#include "plugins/physics/debug/PhysicsDebugPlugin.hpp"

#include <array>
#include <span>
#include <string>
#include <string_view>

#include "aylo/contract/platform/event/Event.hpp"
#include "aylo/contract/platform/input/Key.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/Shape.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/event/Events.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/EventReader.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "plugins/graphics/BackendRegistry.hpp"
#include "plugins/graphics/GraphicsPlugin.hpp"
#include "plugins/graphics/GraphicsResources.hpp"  // IWYU pragma: keep
#include "plugins/input/InputEvents.hpp"           // IWYU pragma: keep
#include "plugins/input/InputPlugin.hpp"
#include "plugins/physics/Collider.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderAssets.hpp"
#include "plugins/physics/ComponentOptions.hpp"
#include "plugins/physics/Joint.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/Velocity.hpp"
#include "plugins/physics/Velocity3D.hpp"
#include "plugins/physics/debug/PhysicsDebug.hpp"
#include "plugins/physics/debug/PhysicsDebugSettings.hpp"
#include "plugins/physics/debug/PhysicsDebugShapes.hpp"
#include "plugins/shape/ShapePlugin.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace aylo::plugins::physics::debug {
namespace {
/// @brief Update: flips PhysicsDebugSettings::enabled when the toggle key is pressed (not on auto-repeat).
void toggleDebug(ecs::ResMut<PhysicsDebugSettings> settings,
                 ecs::EventReader<contract::platform::event::KeyPressed> pressed) {
    const contract::platform::input::Key toggleKey = settings.get().toggleKey;
    for (const contract::platform::event::KeyPressed& event : pressed) {
        if (toggleKey != contract::platform::input::Key::kUnknown && event.key == toggleKey && !event.repeat) {
            settings->enabled = !settings.get().enabled;
        }
    }
}

/// @return The colour an entity is drawn in, or nothing when it is not drawn: PhysicsDebug chooses it, drawAll draws
/// the others in the settings' colour.
const contract::renderer::Color* colorOf(const PhysicsDebug* debug, bool wanted, const PhysicsDebugSettings& settings) {
    if (debug != nullptr) {
        return wanted || settings.drawAll ? &debug->color : nullptr;
    }
    return settings.drawAll ? &settings.color : nullptr;
}

/// @brief The 3D colliders the debug view may draw.
using Colliders3D = ecs::Query<const Collider3D, const transform::GlobalTransform3D, ecs::Optional<const PhysicsDebug>>;
/// @brief The 3D velocities the debug view may draw.
using Moving3D = ecs::Query<const Velocity3D, const transform::GlobalTransform3D, ecs::Optional<const PhysicsDebug>>;

/// @brief The 2D joints the debug view may draw.
using Joints = ecs::Query<const Joint, const transform::GlobalTransform2D, ecs::Optional<const PhysicsDebug>>;
/// @brief The 3D joints the debug view may draw.
using Joints3D = ecs::Query<const Joint3D, const transform::GlobalTransform3D, ecs::Optional<const PhysicsDebug>>;

/// @brief Draws the chosen entities' joints, up to the other body.
void drawJoints(contract::renderer::IRenderer& renderer, const PhysicsDebugSettings& settings, Joints& joints,
                ecs::Query<const transform::GlobalTransform2D>& places, Joints3D& joints3D,
                ecs::Query<const transform::GlobalTransform3D>& places3D) {
    for (auto [entity, joint, transform, debug] : joints) {
        const contract::renderer::Color* color = colorOf(debug, debug != nullptr && debug->shape, settings);
        if (color == nullptr) {
            continue;
        }
        const transform::GlobalTransform2D* connected = nullptr;
        if (auto found = places.get(joint.connected)) {
            connected = &std::get<1>(*found);
        }
        for (const contract::renderer::Shape& stroke :
             debugJoint(joint, transform, connected, *color, settings.outlineThickness)) {
            renderer.draw(stroke);
        }
    }
    if (!renderer.supports3D()) {
        return;
    }
    for (auto [entity, joint, transform, debug] : joints3D) {
        const contract::renderer::Color* color = colorOf(debug, debug != nullptr && debug->shape, settings);
        if (color == nullptr) {
            continue;
        }
        const transform::GlobalTransform3D* connected = nullptr;
        if (auto found = places3D.get(joint.connected)) {
            connected = &std::get<1>(*found);
        }
        renderer.drawLines3D(debugJoint3D(joint, transform, connected, *color));
    }
}

/// @brief Draws the chosen 3D entities' collider wireframes and velocity arrows, as 3D lines (a renderer that draws no
/// 3D gets none).
void drawDebug3D(contract::renderer::IRenderer& renderer, const PhysicsDebugSettings& settings,
                 const ColliderAssets& assets, Colliders3D& colliders, Moving3D& moving) {
    if (!renderer.supports3D()) {
        return;
    }
    for (auto [entity, collider, transform, debug] : colliders) {
        if (const contract::renderer::Color* color = colorOf(debug, debug != nullptr && debug->shape, settings)) {
            renderer.drawLines3D(debugCollider3DLines(collider, transform, *color, assets.get(collider.asset)));
        }
    }
    for (auto [entity, velocity, transform, debug] : moving) {
        if (const contract::renderer::Color* color = colorOf(debug, debug != nullptr && debug->velocity, settings)) {
            const contract::renderer::Lines3D arrow =
                debugVelocityArrow3D(transform.position, velocity.linear, settings.velocityScale, *color);
            if (!arrow.points.empty()) {
                renderer.drawLines3D(arrow);
            }
        }
    }
}

/// @brief Render, after the sprites: draws the chosen entities' collider outlines, velocity arrows and joints, 2D and
/// 3D.
/// @details The 3D lines are drawn in the 3D world, under the 2D one, whenever in the frame they are given.
void drawDebug(
    ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::Res<PhysicsDebugSettings> settings,
    ecs::Res<ColliderAssets> assets,
    ecs::Query<const Collider, const transform::GlobalTransform2D, ecs::Optional<const PhysicsDebug>> colliders,
    ecs::Query<const Velocity, const transform::GlobalTransform2D, ecs::Optional<const PhysicsDebug>> moving,
    Colliders3D colliders3D, Moving3D moving3D, Joints joints, Joints3D joints3D,
    ecs::Query<const transform::GlobalTransform2D> places, ecs::Query<const transform::GlobalTransform3D> places3D) {
    if (!settings->enabled || backend->renderer == nullptr) {
        return;
    }
    contract::renderer::IRenderer& renderer = *backend->renderer;
    drawDebug3D(renderer, *settings, *assets, colliders3D, moving3D);
    drawJoints(renderer, *settings, joints, places, joints3D, places3D);
    for (auto [entity, collider, transform, debug] : colliders) {
        if (const contract::renderer::Color* color = colorOf(debug, debug != nullptr && debug->shape, *settings)) {
            renderer.draw(debugColliderShape(collider, transform, *color, settings->outlineThickness));
        }
    }
    for (auto [entity, velocity, transform, debug] : moving) {
        if (const contract::renderer::Color* color = colorOf(debug, debug != nullptr && debug->velocity, *settings)) {
            for (const contract::renderer::Shape& stroke :
                 debugVelocityArrow(transform.position, velocity.linear, settings->velocityScale, *color,
                                    settings->outlineThickness)) {
                renderer.draw(stroke);
            }
        }
    }
}
}  // namespace

std::string_view PhysicsDebugPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> PhysicsDebugPlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 4> kDependencies{graphics::GraphicsPlugin::kName,
                                                                   input::InputPlugin::kName, shape::ShapePlugin::kName,
                                                                   transform::TransformPlugin::kName};
    return kDependencies;
}

PhysicsDebugPlugin::PhysicsDebugPlugin(PhysicsDebugSettings settings) : _settings{settings} {}

void PhysicsDebugPlugin::build(ecs::App& app) {
    static_cast<void>(app.getWorld().getComponents().registerType<Collider>(kColliderOptions));
    static_cast<void>(app.getWorld().getComponents().registerType<Velocity>());
    static_cast<void>(app.getWorld().getComponents().registerType<Collider3D>(kColliderOptions));
    static_cast<void>(app.getWorld().getComponents().registerType<Velocity3D>());
    static_cast<void>(app.getWorld().getComponents().registerType<Joint>());
    static_cast<void>(app.getWorld().getComponents().registerType<Joint3D>());
    static_cast<void>(app.getWorld().getComponents().registerType<PhysicsDebug>());
    static_cast<void>(app.getWorld().getEvents().registerType<contract::platform::event::KeyPressed>());
    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertIfAbsent<ColliderAssets>();  // the PhysicsPlugin's, whichever is built first
    if (_settings) {
        resources.insert(*_settings);
    } else {
        resources.insertIfAbsent<PhysicsDebugSettings>();
    }
    app.addSystem(ecs::Phase::kUpdate, std::string{kToggleSystem}, &toggleDebug).setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kDrawSystem}, &drawDebug)
        .after(std::string{shape::ShapePlugin::kDrawSystem})
        .before(std::string{graphics::GraphicsPlugin::kEndFrameSystem})
        .setSide(ecs::Side::kClient);
}

}  // namespace aylo::plugins::physics::debug
