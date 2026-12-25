/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** main
*/

// Draws a field of small models with Vulkan and prints, every second, the frames per second and how many model parts
// were drawn and skipped: a load to measure the renderer with. The camera stands in the middle of the field and turns
// around, so what is out of the view changes.
//
// Options: --models N (1000), --lights N adds N coloured point lights moving over a floor (0), --seconds N quits after
// N seconds, --still keeps the camera from turning, --msaa N draws with N samples per pixel (vulkan.msaa), --uncapped
// does not wait for the screen (vulkan.presentMode "immediate"), --validate turns the validation layer on.

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <iostream>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/contract/renderer/drawing/Light3D.hpp"
#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "aylo/contract/renderer/stats/FrameStats.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/AppExit.hpp"
#include "aylo/ecs/app/MinimalPlugins.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/system/EventWriter.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "core/config/Settings.hpp"
#include "platform/glfw/Registration.hpp"
#include "plugins/graphics/BackendRegistry.hpp"
#include "plugins/graphics/GraphicsPlugin.hpp"
#include "plugins/input/InputPlugin.hpp"
#include "plugins/transform/TransformPlugin.hpp"
#include "render/vulkan/Registration.hpp"

using namespace aylo;
using namespace aylo::contract::renderer;

namespace {
constexpr float kSpacing = 2.0F;       // Metres between two models.
constexpr float kTurnSeconds = 10.0F;  // One turn of the camera.
constexpr std::uint32_t kSides = 24;   // Facets around a model: 24 * 12 * 2 triangles.
constexpr std::uint32_t kRings = 12;
constexpr float kLightRange = 6.0F;  // Metres a moving light reaches.

// What was asked on the command line.
struct Options {
    std::uint32_t models = 1000;
    std::uint32_t lights = 0;
    std::uint32_t msaa = 1;  // Samples per pixel: 1, 2 or 4.
    float seconds = 0.0F;    // 0: until the window is closed.
    bool still = false;
    bool uncapped = false;
    bool validate = false;
};

// The demo: what it draws, and what it measured since it last printed.
struct Field {
    Options options;
    StaticMeshId ball;
    std::vector<glm::mat4> places;
    std::vector<Light3D> lights;
    float elapsed = 0.0F;
    float sincePrint = 0.0F;
    std::uint32_t frames = 0;
};
AYLO_ECS_RESOURCE(Field, "example.Field");

// A ball of radius 0.5, one part.
StaticMeshDesc makeBall() {
    StaticMeshDesc desc;
    for (std::uint32_t ring = 0; ring <= kRings; ++ring) {
        const float polar = std::numbers::pi_v<float> * static_cast<float>(ring) / static_cast<float>(kRings);
        for (std::uint32_t side = 0; side <= kSides; ++side) {
            const float turn = 2.0F * std::numbers::pi_v<float> * static_cast<float>(side) / static_cast<float>(kSides);
            const glm::vec3 normal{std::sin(polar) * std::cos(turn), std::cos(polar), std::sin(polar) * std::sin(turn)};
            desc.vertices.push_back(StaticMeshVertex{.position = normal * 0.5F, .normal = normal});
        }
    }
    const std::uint32_t row = kSides + 1;
    for (std::uint32_t ring = 0; ring < kRings; ++ring) {
        for (std::uint32_t side = 0; side < kSides; ++side) {
            const std::uint32_t corner = (ring * row) + side;
            for (const std::uint32_t index :
                 {corner, corner + 1, corner + row, corner + 1, corner + row + 1, corner + row}) {
                desc.indices.push_back(index);
            }
        }
    }
    desc.parts.push_back(StaticMeshPart{.indexOffset = 0,
                                        .indexCount = static_cast<std::uint32_t>(desc.indices.size()),
                                        .baseColor = Color{0.9F, 0.5F, 0.2F, 1.0F},
                                        .doubleSided = false});
    return desc;
}

// The places of `count` models, in a square around the camera.
std::vector<glm::mat4> makePlaces(std::uint32_t count) {
    const auto side = static_cast<std::uint32_t>(std::ceil(std::sqrt(static_cast<float>(count))));
    const float half = static_cast<float>(side - 1) * 0.5F;
    std::vector<glm::mat4> places;
    for (std::uint32_t index = 0; index < count; ++index) {
        const std::uint32_t row = index / side;
        const glm::vec3 cell{static_cast<float>(index % side) - half, 0.0F, static_cast<float>(row) - half};
        places.push_back(glm::translate(glm::mat4{1.0F}, cell * kSpacing));
    }
    return places;
}

// The frame's lights: the sun, dim when there are others, and `count` coloured point lights over the field, each going
// round its own place.
void placeLights(std::vector<Light3D>& lights, const Options& options, float elapsed) {
    lights.clear();
    lights.push_back(Light3D{.kind = LightKind3D::kDirectional,
                             .direction = glm::normalize(glm::vec3{-0.4F, -1.0F, -0.3F}),
                             .intensity = options.lights > 0 ? 0.1F : 3.0F});
    const float half = std::sqrt(static_cast<float>(options.models)) * kSpacing * 0.5F;
    for (std::uint32_t index = 0; index < options.lights; ++index) {
        // The golden angle spreads the lights evenly over a disc.
        const float turn = static_cast<float>(index) * std::numbers::pi_v<float> * (3.0F - std::sqrt(5.0F));
        const float away = half * std::sqrt((static_cast<float>(index) + 0.5F) / static_cast<float>(options.lights));
        const float phase = elapsed + static_cast<float>(index);
        lights.push_back(Light3D{
            .kind = LightKind3D::kPoint,
            .position = {(std::cos(turn) * away) + std::cos(phase), 1.0F, (std::sin(turn) * away) + std::sin(phase)},
            .color = {0.5F + (0.5F * std::cos(turn)), 0.5F + (0.5F * std::cos(turn + 2.1F)),
                      0.5F + (0.5F * std::cos(turn + 4.2F))},
            .intensity = 60.0F,
            .range = kLightRange});
    }
}

// Prints what the last second gave.
void report(Field& field, const FrameStats& stats) {
    std::cout << std::format("{:.0f} frames per second, {:.2f} ms; {} parts drawn in {} calls, {} out of view\n",
                             static_cast<float>(field.frames) / field.sincePrint,
                             1000.0F * field.sincePrint / static_cast<float>(field.frames), stats.modelParts,
                             stats.modelCalls, stats.culledParts)
              << std::flush;
    field.sincePrint = 0.0F;
    field.frames = 0;
}

// Render: the frame's view, its light and every model.
void drawField(ecs::NonSendMut<plugins::graphics::Backend> backend, ecs::Res<ecs::Time> time, ecs::ResMut<Field> field,
               ecs::EventWriter<ecs::AppExit> exit) {
    if (backend->renderer == nullptr) {
        return;
    }
    IRenderer& renderer = *backend->renderer;
    field->elapsed += time->delta;
    field->sincePrint += time->delta;
    ++field->frames;
    if (field->sincePrint >= 1.0F) {
        report(*field, renderer.getFrameStats());
    }
    if (field->options.seconds > 0.0F && field->elapsed >= field->options.seconds) {
        exit.send(ecs::AppExit{.code = 0});
    }
    if (field->places.empty()) {
        field->ball = renderer.createStaticMesh(makeBall());
        field->places = makePlaces(field->options.models);
    }
    const float turn = field->options.still ? 0.0F : 2.0F * std::numbers::pi_v<float> * field->elapsed / kTurnSeconds;
    renderer.setView3D(
        View3D{.position = {0.0F, 3.0F, 0.0F}, .rotation = {0.0F, std::sin(turn / 2.0F), 0.0F, std::cos(turn / 2.0F)}});
    placeLights(field->lights, field->options, field->options.still ? 0.0F : field->elapsed);
    renderer.setLights3D(field->lights, Environment3D{});
    if (field->options.lights > 0) {
        // The floor: a ball flattened, wider than the field.
        const glm::mat4 floor = glm::translate(glm::mat4{1.0F}, glm::vec3{0.0F, -0.5F, 0.0F});
        renderer.drawStaticMesh(StaticMeshDraw{
            .mesh = field->ball, .world = glm::scale(floor, glm::vec3{200.0F, 0.02F, 200.0F}), .color = Color{}});
    }
    for (const glm::mat4& place : field->places) {
        renderer.drawStaticMesh(StaticMeshDraw{.mesh = field->ball, .world = place});
    }
}

// The window, the renderer and, when asked, the validation layer.
core::config::Settings makeSettings(const Options& options) {
    core::config::Settings settings;
    settings.set("platform", "glfw");
    settings.set("renderer", "vulkan");
    settings.set("window.title", "Vulkan many models");
    settings.set("window.size", std::vector<double>{1280.0, 720.0});
    settings.set("vulkan.msaa", static_cast<double>(options.msaa));
    if (options.uncapped) {
        settings.set("vulkan.presentMode", "immediate");
    }
    if (options.validate) {
        settings.set("vulkan.layers", std::vector<std::string>{"VK_LAYER_KHRONOS_validation"});
        settings.set("vulkan.debugging", true);
    }
    return settings;
}

// Reads the number after an option; keeps `value` when it is not one.
template <typename Number>
void readNumber(std::string_view text, Number& value) {
    std::from_chars(std::to_address(text.begin()), std::to_address(text.end()), value);
}

Options readOptions(std::span<char*> arguments) {
    Options options;
    std::string_view previous;
    for (const char* const given : arguments) {
        const std::string_view argument{given};
        if (previous == "--models") {
            readNumber(argument, options.models);
        } else if (previous == "--lights") {
            readNumber(argument, options.lights);
        } else if (previous == "--msaa") {
            readNumber(argument, options.msaa);
        } else if (previous == "--seconds") {
            readNumber(argument, options.seconds);
        }
        options.still = options.still || argument == "--still";
        options.uncapped = options.uncapped || argument == "--uncapped";
        options.validate = options.validate || argument == "--validate";
        previous = argument;
    }
    return options;
}
}  // namespace

int main(int argc, char** argv) {
    const Options options = readOptions(std::span{argv, static_cast<std::size_t>(argc)});
    try {
        auto registry = std::make_unique<plugins::graphics::BackendRegistry>();
        platform::glfw::registerPlatform(registry->platforms);
        render::vulkan::registerRenderer(registry->renderers);

        ecs::App app;
        app.addPlugins(ecs::MinimalPlugins{})
            .addPlugin(aylo::plugins::transform::TransformPlugin{})
            .addPlugin(aylo::plugins::input::InputPlugin{})
            .addPlugin(plugins::graphics::GraphicsPlugin{std::move(registry), makeSettings(options)});
        app.insertResource(Field{.options = options});
        app.addSystem(ecs::Phase::kRender, "example.drawField", &drawField)
            .after(std::string{plugins::graphics::GraphicsPlugin::kSpritesSystem})
            .before(std::string{plugins::graphics::GraphicsPlugin::kEndFrameSystem});
        return app.run();
    } catch (const std::exception& error) {
        std::cerr << "VulkanManyModels: " << error.what() << '\n';
    } catch (...) {
        std::cerr << "VulkanManyModels: unknown error\n";
    }
    return 1;
}
