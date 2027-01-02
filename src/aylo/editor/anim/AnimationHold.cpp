/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** AnimationHold
*/

#include "AnimationHold.hpp"

#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "plugins/animation/AnimatorHold.hpp"

namespace aylo::editor::anim {

namespace {
using plugins::animation::AnimatorHold;
using plugins::animation::HoldMode;

/// @brief What holdAnimators() said last.
struct HeldAnimators {
    bool playing{false};                 ///< Whether the game is played.
    std::vector<ecs::Entity> previewed;  ///< The entities previewed.
};
AYLO_ECS_RESOURCE(HeldAnimators, "aylo.editor.HeldAnimators");

/// @brief PreUpdate: holds the animators for the frame.
void hold(ecs::Res<HeldAnimators> held, ecs::ResMut<AnimatorHold> animators) {
    animators->mode = held->playing ? HoldMode::kStill : HoldMode::kRest;
    animators->except = held->previewed;
}

/// @brief Update, which runs in the frames that simulate only, a game's and a step of a paused one: lets them play.
void release(ecs::ResMut<AnimatorHold> animators) { animators->mode = HoldMode::kNone; }
}  // namespace

void addHoldAnimatorsSystems(ecs::App& app) {
    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertIfAbsent<HeldAnimators>();
    resources.insertIfAbsent<AnimatorHold>();  // the animation plugin's, if the game lists it
    app.addSystem(ecs::Phase::kPreUpdate, "aylo.editor.HoldAnimators", &hold).setSide(ecs::Side::kBoth);
    app.addSystem(ecs::Phase::kUpdate, "aylo.editor.ReleaseAnimators", &release).setSide(ecs::Side::kBoth);
}

void holdAnimators(ecs::World& world, bool playing, std::vector<ecs::Entity> previewed) {
    if (auto held = world.getResources().getMut<HeldAnimators>()) {
        held->playing = playing;
        held->previewed = std::move(previewed);
    }
}

}  // namespace aylo::editor::anim
