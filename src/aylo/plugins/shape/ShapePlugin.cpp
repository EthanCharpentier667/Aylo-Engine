/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ShapePlugin
*/

#include "plugins/shape/ShapePlugin.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Shape.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "plugins/graphics/BackendRegistry.hpp"
#include "plugins/graphics/GraphicsPlugin.hpp"
#include "plugins/graphics/GraphicsResources.hpp"  // IWYU pragma: keep
#include "plugins/shape/ShapeDrawing.hpp"
#include "plugins/shape/ShapeRenderer.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace aylo::plugins::shape {

namespace {
/// @brief Render, client: draws the entities with a GlobalTransform2D and a ShapeRenderer, by layer, over the sprites.
void drawShapes(ecs::NonSendMut<plugins::graphics::Backend> backend,
                ecs::Query<const transform::GlobalTransform2D, const ShapeRenderer, ecs::Enabled> shapes) {
    if (backend->renderer == nullptr) {
        return;
    }
    std::vector<std::pair<std::int32_t, contract::renderer::Shape>> drawn;
    for (auto [entity, global, shape] : shapes) {
        drawn.emplace_back(shape.layer, toShape(global, shape));
    }
    std::ranges::stable_sort(drawn, {}, &std::pair<std::int32_t, contract::renderer::Shape>::first);
    for (const auto& [layer, shape] : drawn) {
        backend->renderer->draw(shape);
    }
}
}  // namespace

std::string_view ShapePlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> ShapePlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 2> kDependencies{graphics::GraphicsPlugin::kName,
                                                                   transform::TransformPlugin::kName};
    return kDependencies;
}

void ShapePlugin::build(ecs::App& app) {
    static_cast<void>(app.getWorld().getComponents().registerType<ShapeRenderer>());
    app.addSystem(ecs::Phase::kRender, std::string{kDrawSystem}, &drawShapes)
        .after(std::string{graphics::GraphicsPlugin::kSpritesSystem})
        .before(std::string{graphics::GraphicsPlugin::kEndFrameSystem})
        .setSide(ecs::Side::kClient);
}

}  // namespace aylo::plugins::shape
