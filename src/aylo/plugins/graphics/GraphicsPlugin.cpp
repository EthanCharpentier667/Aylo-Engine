/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** GraphicsPlugin
*/

#include "GraphicsPlugin.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <glm/common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "aylo/contract/platform/WindowConfig.hpp"
#include "aylo/contract/platform/event/Event.hpp"
#include "aylo/contract/renderer/drawing/BlendMode.hpp"
#include "aylo/contract/renderer/drawing/Light3D.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/Overlay.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/CameraView.hpp"
#include "aylo/contract/renderer/view/View.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/AppExit.hpp"
#include "aylo/ecs/event/Events.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/Schedule.hpp"
#include "aylo/ecs/system/EventReader.hpp"
#include "aylo/ecs/system/EventWriter.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "core/asset/AssetId.hpp"
#include "core/config/Settings.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/graphics/BackendRegistry.hpp"
#include "plugins/graphics/Camera.hpp"
#include "plugins/graphics/CursorCapture.hpp"
#include "plugins/graphics/GraphicsResources.hpp"
#include "plugins/graphics/Light.hpp"
#include "plugins/graphics/Lines3D.hpp"
#include "plugins/graphics/OverlayQueue.hpp"
#include "plugins/graphics/PlatformEventFilter.hpp"
#include "plugins/graphics/SpriteQueue.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/graphics/TextureCalls.hpp"
#include "plugins/graphics/ToolFrame.hpp"
#include "plugins/graphics/VisibleArea.hpp"
#include "plugins/graphics/WindowCalls.hpp"
#include "plugins/graphics/WindowEvents.hpp"  // IWYU pragma: keep
#include "plugins/input/InputEvents.hpp"      // IWYU pragma: keep
#include "plugins/input/InputPlugin.hpp"
#include "plugins/input/PlatformEvent.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformMath.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace aylo::plugins::graphics {
namespace {
/// @return Whether the window shows nothing (minimized: a 0x0 framebuffer), so there is no frame to draw.
[[nodiscard]] bool isMinimized(const plugins::graphics::Backend& backend) {
    const glm::uvec2 size = backend.platform->getFramebufferSize();
    return size.x == 0 || size.y == 0;
}

/// @return Whether the Startup system created the backend.
[[nodiscard]] bool isStarted(const plugins::graphics::Backend& backend) noexcept {
    return backend.platform != nullptr && backend.renderer != nullptr;
}

/// @brief Startup: creates the platform and the renderer the configuration names.
void createBackend(ecs::NonSendMut<BackendSetup> setup, ecs::NonSendMut<plugins::graphics::Backend> backend,
                   ecs::NonSend<ToolFrame> tool, ecs::ResMut<CursorCapture> cursor) {
    *backend = setup->registry->createBackend(setup->settings, tool->window);
    cursor->wanted = contract::platform::WindowConfig::fromSettings(setup->settings.section("window")).captureCursor;
}

/// @brief PreUpdate, after the events: captures the cursor while the game wants it, the window has the focus and, if a
/// tool draws over the game, the tool lends it (the editor, only to its focused Game panel); releases it otherwise.
void applyCursorCapture(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::NonSend<ToolFrame> tool,
                        ecs::ResMut<CursorCapture> cursor,
                        ecs::EventReader<contract::platform::event::FocusChanged> focus) {
    for (const contract::platform::event::FocusChanged& changed : focus) {
        cursor->focused = changed.focused;
    }
    plugins::graphics::Backend& started = *backend;
    if (!isStarted(started)) {
        return;
    }
    const bool lent = !tool->draw || tool->lendsCursor;
    const bool capture = cursor->wanted && cursor->focused && lent;
    if (capture != cursor->captured) {
        started.platform->setCursorLocked(capture);
        cursor->captured = capture;
    }
}

/// @brief PreUpdate: sends every event of the platform as an ECS event, resizes the renderer, and asks the App to
/// stop once the window is closed.
void forwardEvents(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::NonSend<PlatformEventFilter> eventFilter,
                   ecs::EventWriter<contract::platform::event::Closed> closed,
                   ecs::EventWriter<contract::platform::event::Resized> resized,
                   ecs::EventWriter<contract::platform::event::FocusChanged> focus,
                   ecs::EventWriter<contract::platform::event::KeyPressed> keyPressed,
                   ecs::EventWriter<contract::platform::event::KeyReleased> keyReleased,
                   ecs::EventWriter<contract::platform::event::TextEntered> text,
                   ecs::EventWriter<contract::platform::event::MouseMoved> mouseMoved,
                   ecs::EventWriter<contract::platform::event::MouseButtonPressed> buttonPressed,
                   ecs::EventWriter<contract::platform::event::MouseButtonReleased> buttonReleased,
                   ecs::EventWriter<contract::platform::event::MouseScrolled> scrolled,
                   ecs::EventWriter<contract::platform::event::GamepadConnected> gamepadConnected,
                   ecs::EventWriter<contract::platform::event::GamepadDisconnected> gamepadDisconnected,
                   ecs::EventWriter<contract::platform::event::GamepadButtonPressed> gamepadPressed,
                   ecs::EventWriter<contract::platform::event::GamepadButtonReleased> gamepadReleased,
                   ecs::EventWriter<contract::platform::event::GamepadAxisMoved> gamepadAxis,
                   ecs::EventWriter<plugins::input::PlatformEvent> platformEvents,
                   ecs::EventWriter<ecs::AppExit> exit) {
    plugins::graphics::Backend& started = *backend;
    if (!isStarted(started)) {
        return;
    }
    auto writers =
        std::tie(closed, resized, focus, keyPressed, keyReleased, text, mouseMoved, buttonPressed, buttonReleased,
                 scrolled, gamepadConnected, gamepadDisconnected, gamepadPressed, gamepadReleased, gamepadAxis);
    const std::vector<contract::platform::Event> events =
        isMinimized(started) ? started.platform->waitEvents() : started.platform->pollEvents();
    for (const contract::platform::Event& received : events) {
        // The renderer follows the window whatever a tool decides the game sees.
        if (const auto* resize = std::get_if<contract::platform::event::Resized>(&received)) {
            started.renderer->resize({resize->width, resize->height});
        }
        contract::platform::Event event = received;
        if (eventFilter->filter && !eventFilter->filter(event)) {
            continue;
        }
        platformEvents.send(plugins::input::PlatformEvent{.event = event});
        std::visit(
            [&writers](const auto& alternative) {
                using Alternative = std::decay_t<decltype(alternative)>;
                std::get<ecs::EventWriter<Alternative>&>(writers).send(alternative);
            },
            event);
    }
    if (!started.platform->isOpen()) {
        exit.send(ecs::AppExit{.code = 0});
    }
}

/// @brief Render: destroys the unloaded textures and loads the queued ones, before the frame draws them.
void loadTextures(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::ResMut<TextureAssets> textures) {
    plugins::graphics::Backend& started = *backend;
    if (isStarted(started)) {
        updateTextures(*textures, *started.renderer);
    }
}

/// @brief Render: starts the frame, cleared with the ClearColor.
void beginFrame(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::Res<ClearColor> clearColor) {
    plugins::graphics::Backend& started = *backend;
    if (isStarted(started) && !isMinimized(started)) {
        started.renderer->beginFrame(clearColor->value);
    }
}

/// @return The box around what @p view shows in a @p framebufferSize framebuffer, for a renderer of @p viewSize.
graphics::VisibleArea visibleAreaOf(const contract::renderer::View& view, glm::vec2 viewSize,
                                    glm::uvec2 framebufferSize) {
    const contract::renderer::CameraView shown{view, viewSize, framebufferSize};
    const contract::renderer::Viewport& viewport = shown.getViewport();
    const std::array corners{viewport.position, viewport.position + glm::vec2{viewport.size.x, 0.0F},
                             viewport.position + glm::vec2{0.0F, viewport.size.y}, viewport.position + viewport.size};
    graphics::VisibleArea area{.min = shown.screenToWorld(corners.front()),
                               .max = shown.screenToWorld(corners.front())};
    for (const glm::vec2 corner : corners) {
        const glm::vec2 world = shown.screenToWorld(corner);
        area.min = glm::min(area.min, world);
        area.max = glm::max(area.max, world);
    }
    return area;
}

/// @brief Render: shows the world from the camera entity with the highest priority, at its GlobalTransform2D; the first
/// one found wins a tie. Records what the frame shows in the VisibleArea resource.
void applyCamera(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::ResMut<graphics::VisibleArea> visible,
                 ecs::ResMut<graphics::ViewInfo> info,
                 ecs::Query<const transform::GlobalTransform2D, const graphics::Camera2D, ecs::Enabled> cameras) {
    plugins::graphics::Backend& started = *backend;
    if (isStarted(started)) {
        // A scene drawn into a texture is seen as a window of its size: that is the framebuffer the game places things
        // in, and the units of the mouse events a tool hands it (PlatformEventFilter).
        const std::optional<glm::uvec2> scene = started.renderer->getSceneSize();
        const glm::vec2 size = started.renderer->getViewSize();
        const glm::uvec2 framebuffer = scene.value_or(started.platform->getFramebufferSize());
        *info = graphics::ViewInfo{.viewSize = size.x > 0.0F && size.y > 0.0F ? size : glm::vec2{framebuffer},
                                   .framebuffer = framebuffer,
                                   .window = scene.value_or(started.platform->getWindowSize())};
    }
    if (!isStarted(started) || isMinimized(started)) {
        *visible = graphics::VisibleArea{};
        return;
    }
    std::optional<contract::renderer::View> shown;
    std::int32_t shownPriority = 0;
    for (auto [entity, global, camera] : cameras) {
        if (!shown || camera.priority > shownPriority) {
            shown = contract::renderer::View{
                .position = global.position, .rotation = global.rotation, .projection = camera.projection};
            shownPriority = camera.priority;
        }
    }
    if (shown) {
        started.renderer->setView(*shown);
    }
    const glm::vec2 viewSize = started.renderer->getViewSize();
    const glm::uvec2 framebufferSize =
        started.renderer->getSceneSize().value_or(started.platform->getFramebufferSize());
    *visible = visibleAreaOf(shown.value_or(contract::renderer::CameraView::makeDefaultView(viewSize, framebufferSize)),
                             viewSize, framebufferSize);
}

/// @return The view of a Camera3D seen from @p global, its planes and angle kept in a range the projection accepts.
contract::renderer::View3D view3DOf(const transform::GlobalTransform3D& global, const graphics::Camera3D& camera) {
    constexpr float kMinNear = 1e-4F;
    constexpr float kMinFieldOfView = 1.0F;
    constexpr float kMaxFieldOfView = 179.0F;
    const float nearPlane = std::max(camera.nearPlane, kMinNear);
    const float farPlane = std::max(camera.farPlane, nearPlane * 2.0F);
    contract::renderer::Projection3D projection = contract::renderer::Perspective{
        .fieldOfView = glm::radians(std::clamp(camera.fieldOfView, kMinFieldOfView, kMaxFieldOfView)),
        .nearPlane = nearPlane,
        .farPlane = farPlane};
    if (camera.projection == graphics::CameraProjection::kOrthographic) {
        projection = contract::renderer::Orthographic3D{
            .height = std::max(camera.orthographicHeight, kMinNear), .nearPlane = nearPlane, .farPlane = farPlane};
    }
    return contract::renderer::View3D{
        .position = global.position, .rotation = global.rotation, .projection = projection};
}

/// @return Whether the 3D world can be drawn this frame; says once, on a renderer that does not draw 3D, why not.
bool draws3D(plugins::graphics::Backend& backend) {
    if (!isStarted(backend) || isMinimized(backend)) {
        return false;
    }
    if (!backend.renderer->supports3D()) {
        if (!backend.warnedNo3D) {
            std::cerr << "[graphics] This renderer does not draw 3D: the 3D world is not shown "
                         "(docs/3d/design.md).\n";
            backend.warnedNo3D = true;
        }
        return false;
    }
    return true;
}

/// @brief Render: shows the 3D world from the Camera3D entity with the highest priority, at its GlobalTransform3D; the
/// first one found wins a tie. Without one, the frame draws no 3D world.
void applyCamera3D(ecs::NonSendMut<plugins::graphics::Backend> backend,
                   ecs::Query<const transform::GlobalTransform3D, const graphics::Camera3D, ecs::Enabled> cameras) {
    std::optional<contract::renderer::View3D> shown;
    std::int32_t shownPriority = 0;
    for (auto [entity, global, camera] : cameras) {
        if (!shown || camera.priority > shownPriority) {
            shown = view3DOf(global, camera);
            shownPriority = camera.priority;
        }
    }
    if (shown && draws3D(*backend)) {
        backend->renderer->setView3D(*shown);
    }
}

/// @return @p light as the renderer takes it, placed and turned by @p global: it shines along -Z.
contract::renderer::Light3D toLight(const transform::GlobalTransform3D& global, const graphics::Light3D& light) {
    const glm::quat rotation{global.rotation.w, global.rotation.x, global.rotation.y, global.rotation.z};
    const float outer = glm::radians(std::clamp(light.outerConeAngle, 0.0F, 89.9F));
    return contract::renderer::Light3D{
        .kind = static_cast<contract::renderer::LightKind3D>(light.kind),
        .position = global.position,
        .direction = glm::normalize(rotation * glm::vec3{0.0F, 0.0F, -1.0F}),
        .right = glm::normalize(rotation * glm::vec3{1.0F, 0.0F, 0.0F}),
        .color = light.color,
        .intensity = light.kind == graphics::LightKind::kDirectional ? light.intensity : light.power,
        .range = std::max(light.range, 0.0F),
        .innerCone = std::min(glm::radians(std::max(light.innerConeAngle, 0.0F)), outer),
        .outerCone = outer,
        .size = glm::max(light.size, glm::vec2{0.0F}),
        .castShadows = light.castShadows,
        .shadowSoftness = std::max(light.shadowSoftness, 0.0F),
        .shadowBias = std::max(light.shadowBias, 0.0F),
        .shadowNormalBias = std::max(light.shadowNormalBias, 0.0F)};
}

/// @return @p shown as the renderer takes it: its sky an image if it names a loaded one, else a gradient if it asks for
/// one, else none.
contract::renderer::Environment3D toEnvironment(const graphics::Environment3D& shown, const TextureAssets& textures) {
    contract::renderer::Environment3D environment{.ambient = shown.ambient,
                                                  .strength = shown.strength,
                                                  .shadowCascades = shown.shadowCascades,
                                                  .shadowResolution = shown.shadowResolution,
                                                  .shadowDistance = shown.shadowDistance,
                                                  .skyTop = shown.skyTop,
                                                  .skyHorizon = shown.skyHorizon,
                                                  .skyBottom = shown.skyBottom,
                                                  .skyIntensity = shown.skyIntensity,
                                                  .skyRotation = shown.skyRotation,
                                                  .lightingFromSky = shown.lightingFromSky};
    if (shown.skyTexture != core::asset::AssetId{}) {
        if (const std::optional<contract::renderer::TextureId> texture = textures.getTexture(shown.skyTexture)) {
            environment.sky = contract::renderer::SkyKind::kTexture;
            environment.skyTexture = *texture;
        }
    } else if (shown.skyGradient) {
        environment.sky = contract::renderer::SkyKind::kGradient;
    }
    return environment;
}

/// @brief Render: gives the renderer the enabled lights of the 3D world, in the world's space, and the ambient light of
/// the Environment3D with the highest priority, with its sky (its image once loaded). Nothing when no light and no
/// environment exist, so a game without them costs nothing.
void applyLights3D(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::Res<TextureAssets> textures,
                   ecs::Query<const transform::GlobalTransform3D, const graphics::Light3D, ecs::Enabled> lights,
                   ecs::Query<const graphics::Environment3D, ecs::Enabled> environments) {
    std::vector<contract::renderer::Light3D> given;
    for (auto [entity, global, light] : lights) {
        if (light.enabled) {
            given.push_back(toLight(global, light));
        }
    }
    std::optional<contract::renderer::Environment3D> environment;
    std::int32_t environmentPriority = 0;
    for (auto [entity, shown] : environments) {
        if (!environment || shown.priority > environmentPriority) {
            environment = toEnvironment(shown, *textures);
            environmentPriority = shown.priority;
        }
    }
    if ((given.empty() && !environment) || !isStarted(*backend)) {
        return;
    }
    if (!backend->renderer->supportsLights3D()) {
        if (!backend->warnedNoLights) {
            std::cerr << "[graphics] This renderer does not light the 3D world: its lights are ignored "
                         "(docs/3d/rendering.md).\n";
            backend->warnedNoLights = true;
        }
        return;
    }
    backend->renderer->setLights3D(given, environment.value_or(contract::renderer::Environment3D{}));
}

/// @brief Render: draws every Lines3D at its entity's GlobalTransform3D.
void drawLines3D(ecs::NonSendMut<plugins::graphics::Backend> backend,
                 ecs::Query<const transform::GlobalTransform3D, const graphics::Lines3D, ecs::Enabled> sets) {
    bool checked = false;
    for (auto [entity, global, lines] : sets) {
        if (!checked) {
            if (!draws3D(*backend)) {
                return;
            }
            checked = true;
        }
        if (lines.points.size() >= 2) {
            backend->renderer->drawLines3D(contract::renderer::Lines3D{
                .points = lines.points, .color = lines.color, .world = transform::toMatrix(global)});
        }
    }
}

/// @return Where an item goes in its layer: the cutout ones first, then the alpha-blended ones, then the additive ones.
int blendRank(const SpriteQueue::Item& item) {
    switch (item.getBlend()) {
        case contract::renderer::BlendMode::kCutout:
            return 0;
        case contract::renderer::BlendMode::kAlpha:
            return 1;
        case contract::renderer::BlendMode::kAdditive:
            return 2;
    }
    return 1;
}

/// @return Whether @p left is drawn before @p right (see SpriteQueue): by layer, then cutout, alpha and additive; the
/// cutout and alpha items by their order, since swapping two that overlap changes the picture; the additive ones by
/// texture, since adding is the same in any order and grouping them makes fewer draws.
bool drawsBefore(const SpriteQueue::Item& left, const SpriteQueue::Item& right) {
    if (left.layer != right.layer) {
        return left.layer < right.layer;
    }
    const int leftRank = blendRank(left);
    const int rightRank = blendRank(right);
    if (leftRank != rightRank) {
        return leftRank < rightRank;
    }
    if (left.getBlend() == contract::renderer::BlendMode::kAdditive) {
        return left.getTexture().index < right.getTexture().index;
    }
    return left.order < right.order;
}

/// @brief Render: draws what the plugins pushed to the SpriteQueue in the order SpriteQueue describes, and empties it.
void drawSprites(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::ResMut<SpriteQueue> queue) {
    plugins::graphics::Backend& started = *backend;
    std::vector<SpriteQueue::Item> items = queue->take();
    if (!isStarted(started) || isMinimized(started)) {
        return;
    }
    std::ranges::stable_sort(items, &drawsBefore);
    for (const SpriteQueue::Item& item : items) {
        std::visit([&started](const auto& drawn) { started.renderer->draw(drawn); }, item.drawing);
    }
}

/// @brief Render: shows what was drawn since beginFrame().
void endFrame(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::ResMut<graphics::OverlayQueue> overlay,
              ecs::NonSend<ToolFrame> tool) {
    plugins::graphics::Backend& started = *backend;
    const std::vector<contract::renderer::OverlayItem> items = overlay->take();
    if (isStarted(started) && !isMinimized(started)) {
        if (!items.empty()) {
            started.renderer->drawOverlay(items);
        }
        if (tool->draw) {
            tool->draw(*started.platform, *started.renderer);
        }
        started.renderer->endFrame();
    }
}

/// @brief Registers the event `T`, so it can be read before the first frame sends one.
template <typename T>
void registerEvent(ecs::Events& events) {
    static_cast<void>(events.registerType<T>());
}
}  // namespace

GraphicsPlugin::GraphicsPlugin(std::unique_ptr<plugins::graphics::BackendRegistry> registry,
                               core::config::Settings settings)
    : _registry{std::move(registry)}, _settings{std::move(settings)} {
    const core::config::Settings graphics = _settings.section("graphics");
    const ClearColor clearColor = ClearColor::fromSettings(graphics);
    if (graphics.has("clearColor")) {
        _clearColor = clearColor;
    }
}

std::string_view GraphicsPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> GraphicsPlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 2> kDependencies{input::InputPlugin::kName,
                                                                   transform::TransformPlugin::kName};
    return kDependencies;
}

void GraphicsPlugin::build(ecs::App& app) {
    ecs::Events& events = app.getWorld().getEvents();
    registerEvent<plugins::input::PlatformEvent>(events);
    registerEvent<contract::platform::event::Closed>(events);
    registerEvent<contract::platform::event::Resized>(events);
    registerEvent<contract::platform::event::TextEntered>(events);
    registerEvent<contract::platform::event::FocusChanged>(events);
    registerEvent<contract::platform::event::KeyPressed>(events);
    registerEvent<contract::platform::event::KeyReleased>(events);
    registerEvent<contract::platform::event::MouseMoved>(events);
    registerEvent<contract::platform::event::MouseButtonPressed>(events);
    registerEvent<contract::platform::event::MouseButtonReleased>(events);
    registerEvent<contract::platform::event::MouseScrolled>(events);
    registerEvent<contract::platform::event::GamepadConnected>(events);
    registerEvent<contract::platform::event::GamepadDisconnected>(events);
    registerEvent<contract::platform::event::GamepadButtonPressed>(events);
    registerEvent<contract::platform::event::GamepadButtonReleased>(events);
    registerEvent<contract::platform::event::GamepadAxisMoved>(events);

    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertNonSend(BackendSetup{.registry = std::move(_registry), .settings = std::move(_settings)});
    resources.insertNonSend(plugins::graphics::Backend{});
    resources.insertNonSend(PlatformEventFilter{});
    resources.insertNonSend(ToolFrame{});
    // The setting wins over a colour inserted before the plugin; without it, a game keeps the colour it has.
    if (_clearColor) {
        resources.insert(*_clearColor);
    } else {
        resources.insertIfAbsent<ClearColor>();
    }
    resources.insertIfAbsent<CursorCapture>();
    resources.insertIfAbsent<TextureAssets>();
    resources.getMut<TextureAssets>()->setSource(assetSourceOf(resources));
    // An image a capsule names is loaded as engine.assets.texture would, with its defaults (AssetLoaders.hpp).
    addAssetLoader(resources, {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".hdr"},
                   [&resources](const std::filesystem::path& path) {
                       static_cast<void>(resources.requireMut<TextureAssets>()->load(path));
                   });
    resources.insertIfAbsent<graphics::SpriteQueue>();
    resources.insertIfAbsent<graphics::OverlayQueue>();
    resources.insertIfAbsent<graphics::ViewInfo>();
    resources.insertIfAbsent<graphics::VisibleArea>();
    static_cast<void>(app.getWorld().getComponents().registerType<graphics::Camera2D>());
    static_cast<void>(app.getWorld().getComponents().registerType<graphics::Camera3D>());
    static_cast<void>(app.getWorld().getComponents().registerType<graphics::Lines3D>());
    static_cast<void>(app.getWorld().getComponents().registerType<graphics::Light3D>());
    static_cast<void>(app.getWorld().getComponents().registerType<graphics::Environment3D>());
    addTextureCalls(app);
    addWindowCalls(app);

    app.addSystem(ecs::Phase::kStartup, std::string{kCreateSystem}, &createBackend).setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPreUpdate, std::string{kEventsSystem}, &forwardEvents)
        .before(std::string{plugins::input::InputPlugin::kUpdateSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPreUpdate, std::string{kCursorSystem}, &applyCursorCapture)
        .after(std::string{kEventsSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kTexturesSystem}, &loadTextures).setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kBeginFrameSystem}, &beginFrame)
        .after(std::string{kTexturesSystem})
        .setSide(ecs::Side::kClient);
    // The 3D world first, before the 2D camera: every system that draws the 2D world is ordered after the 2D camera, so
    // after the 3D world too.
    app.addSystem(ecs::Phase::kRender, std::string{kCamera3DSystem}, &applyCamera3D)
        .after(std::string{kBeginFrameSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kLights3DSystem}, &applyLights3D)
        .after(std::string{kCamera3DSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kLines3DSystem}, &drawLines3D)
        .after(std::string{kLights3DSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kCameraSystem}, &applyCamera)
        .after(std::string{kLines3DSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kSpritesSystem}, &drawSprites)
        .after(std::string{kCameraSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kRender, std::string{kEndFrameSystem}, &endFrame)
        .after(std::string{kSpritesSystem})
        .setSide(ecs::Side::kClient);
}
}  // namespace aylo::plugins::graphics
