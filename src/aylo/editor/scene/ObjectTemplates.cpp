/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ObjectTemplates
*/

#include "ObjectTemplates.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "NodeCopy.hpp"
#include "SceneEdit.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/panels/AssetKind.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"
#include "plugins/mesh/MeshRenderer.hpp"

namespace aylo::editor::scene {

namespace {
namespace capsule = plugins::capsule;
using panels::AssetKind;

/// @brief The path of the capsule an object is built in: no file has it.
constexpr std::string_view kObjectPath = "@editor/object.capsule";
constexpr std::string_view kHeader = "[capsule format=1]\n\n[node path=\".\"]\n\n";
constexpr std::string_view kCanvasName = "Canvas";
constexpr std::string_view kUiNode = "aylo.UiNode";

constexpr ObjectTemplate kCanvas{
    .group = "UI", .name = kCanvasName, .world = ObjectWorld::kNone, .nodes = R"([node path="Canvas" side=client]
aylo.UiNode = { width = "100%", height = "100%", justify = "center", alignItems = "center", rowGap = 12, ignorePointer = true }
)"};

// The sizes in 2D are in world units, a pixel each in a default view; in 3D, in metres. A thing that is only seen lives
// on the client; one with a collider on both sides, each its own copy, as a static wall does (manual: Capsules, Sides).
constexpr std::array kObjects{
    ObjectTemplate{
        .group = "3D object", .name = "Cube", .world = ObjectWorld::k3D, .nodes = R"([node path="Cube" side=both]
aylo.Transform3D = {}
aylo.MeshRenderer = { mesh = "@aylo/cube.mesh" }
?aylo.Collider3D = { shape = "box" }
)"},
    ObjectTemplate{
        .group = "3D object", .name = "Sphere", .world = ObjectWorld::k3D, .nodes = R"([node path="Sphere" side=both]
aylo.Transform3D = {}
aylo.MeshRenderer = { mesh = "@aylo/sphere.mesh" }
?aylo.Collider3D = { shape = "sphere" }
)"},
    ObjectTemplate{
        .group = "3D object", .name = "Capsule", .world = ObjectWorld::k3D, .nodes = R"([node path="Capsule" side=both]
aylo.Transform3D = {}
aylo.MeshRenderer = { mesh = "@aylo/capsule.mesh" }
?aylo.Collider3D = { shape = "capsule" }
)"},
    ObjectTemplate{.group = "3D object",
                   .name = "Cylinder",
                   .world = ObjectWorld::k3D,
                   .nodes = R"([node path="Cylinder" side=both]
aylo.Transform3D = {}
aylo.MeshRenderer = { mesh = "@aylo/cylinder.mesh" }
?aylo.Collider3D = { shape = "box" }
)"},
    ObjectTemplate{
        .group = "3D object", .name = "Plane", .world = ObjectWorld::k3D, .nodes = R"([node path="Plane" side=both]
aylo.Transform3D = { scale = (10, 1, 10) }
aylo.MeshRenderer = { mesh = "@aylo/plane.mesh" }
?aylo.Collider3D = { shape = "box", size = (10, 0.2, 10), offset = (0, -0.1, 0) }
)"},
    // Turned to shine down and to the side, as a sun does.
    ObjectTemplate{.group = "Light", .name = "Sun", .world = ObjectWorld::k3D, .nodes = R"([node path="Sun" side=client]
aylo.Transform3D = { position = (0, 5, 0), rotation = (-0.408218, 0.234570, 0.109382, 0.875426) }
aylo.Light3D = { kind = "directional", intensity = 1, castShadows = true }
)"},
    ObjectTemplate{.group = "Light",
                   .name = "Point light",
                   .world = ObjectWorld::k3D,
                   .nodes = R"([node path="Point light" side=client]
aylo.Transform3D = { position = (0, 3, 0) }
aylo.Light3D = { kind = "point" }
)"},
    // Looking straight down.
    ObjectTemplate{.group = "Light",
                   .name = "Spot light",
                   .world = ObjectWorld::k3D,
                   .nodes = R"([node path="Spot light" side=client]
aylo.Transform3D = { position = (0, 4, 0), rotation = (-0.707107, 0, 0, 0.707107) }
aylo.Light3D = { kind = "spot", power = 2000 }
)"},
    ObjectTemplate{
        .group = "Light", .name = "Sky", .world = ObjectWorld::kNone, .nodes = R"([node path="Sky" side=client]
aylo.Environment3D = { skyGradient = true, ambient = (0.1, 0.1, 0.12) }
)"},
    ObjectTemplate{
        .group = "Camera", .name = "Camera 3D", .world = ObjectWorld::k3D, .nodes = R"([node path="Camera" side=client]
aylo.Transform3D = { position = (0, 2, 6), rotation = (-0.130526, 0, 0, 0.991445) }
aylo.Camera3D = {}
?aylo.AudioListener = {}
)"},
    ObjectTemplate{
        .group = "Camera", .name = "Camera 2D", .world = ObjectWorld::k2D, .nodes = R"([node path="Camera" side=client]
aylo.Transform2D = {}
aylo.Camera2D = {}
?aylo.AudioListener = {}
)"},
    ObjectTemplate{.group = "2D object",
                   .name = "Rectangle",
                   .world = ObjectWorld::k2D,
                   .nodes = R"([node path="Rectangle" side=client]
aylo.Transform2D = {}
aylo.ShapeRenderer = { kind = "rect", size = (100, 100) }
)"},
    ObjectTemplate{
        .group = "2D object", .name = "Circle", .world = ObjectWorld::k2D, .nodes = R"([node path="Circle" side=client]
aylo.Transform2D = {}
aylo.ShapeRenderer = { kind = "circle", radius = 50 }
)"},
    ObjectTemplate{
        .group = "2D object", .name = "Sprite", .world = ObjectWorld::k2D, .nodes = R"([node path="Sprite" side=client]
aylo.Transform2D = {}
aylo.SpriteRenderer = { texture = {image} }
)"},
    ObjectTemplate{
        .group = "2D object", .name = "Text", .world = ObjectWorld::k2D, .nodes = R"([node path="Text" side=client]
aylo.Transform2D = {}
aylo.TextRenderer = { text = "Text", font = {font}, anchor = (0.5, 0.5) }
)"},
    kCanvas,
    ObjectTemplate{
        .group = "UI", .name = "Panel", .world = ObjectWorld::kUi, .nodes = R"([node path="Panel" side=client]
aylo.UiNode = { width = 320, height = 200, paddingLeft = 16, paddingRight = 16, paddingTop = 16, paddingBottom = 16, rowGap = 12 }
aylo.UiBackground = { color = (0.08, 0.09, 0.12, 0.9), cornerRadius = 8 }
)"},
    ObjectTemplate{.group = "UI", .name = "Text", .world = ObjectWorld::kUi, .nodes = R"([node path="Text" side=client]
aylo.UiNode = {}
aylo.UiText = { text = "Text", font = {font} }
)"},
    ObjectTemplate{
        .group = "UI", .name = "Image", .world = ObjectWorld::kUi, .nodes = R"([node path="Image" side=client]
aylo.UiNode = { width = 100, height = 100 }
aylo.UiImage = { texture = {image} }
)"},
    ObjectTemplate{
        .group = "UI", .name = "Button", .world = ObjectWorld::kUi, .nodes = R"([node path="Button" side=client]
aylo.UiNode = { width = 180, height = 48, justify = "center", alignItems = "center" }
aylo.UiBackground = { cornerRadius = 6 }
aylo.UiInteraction = {}
aylo.UiButton = { action = "button", normalColor = (0.2, 0.45, 0.9, 1), hoveredColor = (0.27, 0.53, 1, 1), pressedColor = (0.14, 0.34, 0.7, 1), disabledColor = (0.3, 0.3, 0.35, 0.6) }

[node path="Button/Label" side=client]
aylo.UiNode = { ignorePointer = true }
aylo.UiText = { text = "Button", font = {font}, size = 20 }
)"},
    ObjectTemplate{
        .group = "UI", .name = "Toggle", .world = ObjectWorld::kUi, .nodes = R"([node path="Toggle" side=client]
aylo.UiNode = { width = 28, height = 28 }
aylo.UiBackground = { color = (0.15, 0.17, 0.22, 1), cornerRadius = 4 }
aylo.UiInteraction = {}
aylo.UiToggle = { action = "toggle", checked = true, markColor = (0.2, 0.6, 1, 1) }
)"},
    ObjectTemplate{
        .group = "UI", .name = "Slider", .world = ObjectWorld::kUi, .nodes = R"([node path="Slider" side=client]
aylo.UiNode = { width = 200, height = 24 }
aylo.UiInteraction = {}
aylo.UiSlider = { action = "slider", value = 0.5 }
)"},
    ObjectTemplate{
        .group = "UI", .name = "Text field", .world = ObjectWorld::kUi, .nodes = R"([node path="Text field" side=client]
aylo.UiNode = { width = 240, height = 40, paddingLeft = 10, paddingRight = 10, paddingTop = 8, overflow = "hidden" }
aylo.UiBackground = { color = (0.15, 0.17, 0.22, 1), cornerRadius = 4 }
aylo.UiInteraction = {}
aylo.UiText = { font = {font}, size = 18 }
aylo.UiTextInput = { action = "field", placeholder = "Type here" }
)"},
    ObjectTemplate{.group = "Effect",
                   .name = "Particles",
                   .world = ObjectWorld::k2D,
                   .nodes = R"([node path="Particles" side=client]
aylo.Transform2D = {}
aylo.ParticleEmitter = { effect = {effect} }
)"},
    ObjectTemplate{
        .group = "Effect", .name = "Sound", .world = ObjectWorld::kNone, .nodes = R"([node path="Sound" side=client]
aylo.AudioSource = {}
)"},
};

/// @brief What an asset becomes: the same text as an object, `{file}` standing for its path.
struct AssetTemplate {
    AssetKind kind;
    ObjectWorld world;
    std::string_view nodes;
};

constexpr std::array kAssetObjects{
    // On both sides, as the shapes of the Create menu: a collider or a Behaviour added to it works on the server.
    AssetTemplate{.kind = AssetKind::kModel, .world = ObjectWorld::k3D, .nodes = R"([node path="Node" side=both]
aylo.Transform3D = {}
aylo.MeshRenderer = { mesh = {file} }
)"},
    AssetTemplate{.kind = AssetKind::kImage, .world = ObjectWorld::k2D, .nodes = R"([node path="Node" side=client]
aylo.Transform2D = {}
aylo.SpriteRenderer = { texture = {file} }
)"},
    AssetTemplate{.kind = AssetKind::kImage, .world = ObjectWorld::kUi, .nodes = R"([node path="Node" side=client]
aylo.UiNode = { width = 100, height = 100 }
aylo.UiImage = { texture = {file} }
)"},
    AssetTemplate{.kind = AssetKind::kParticles, .world = ObjectWorld::k2D, .nodes = R"([node path="Node" side=client]
aylo.Transform2D = {}
aylo.ParticleEmitter = { effect = {file} }
)"},
    AssetTemplate{.kind = AssetKind::kAudio, .world = ObjectWorld::kNone, .nodes = R"([node path="Node" side=client]
aylo.AudioSource = { sound = {file} }
)"},
};

/// @brief The plugin that has each component an object uses, to name it when the project does not list it.
constexpr auto kPluginOf = std::to_array<std::pair<std::string_view, std::string_view>>({
    {"aylo.Transform2D", "aylo.Transform"},
    {"aylo.Transform3D", "aylo.Transform"},
    {"aylo.MeshRenderer", "aylo.Mesh"},
    {"aylo.Light3D", "aylo.graphics"},
    {"aylo.Environment3D", "aylo.graphics"},
    {"aylo.Camera2D", "aylo.graphics"},
    {"aylo.Camera3D", "aylo.graphics"},
    {"aylo.ShapeRenderer", "aylo.Shape"},
    {"aylo.SpriteRenderer", "aylo.SpriteDraw"},
    {"aylo.TextRenderer", "aylo.Text"},
    {"aylo.ParticleEmitter", "aylo.Particle"},
    {"aylo.AudioSource", "aylo.audio"},
});

/// @brief A placeholder of an object's text, the file it stands for, and what to say when the project has none.
struct Placeholder {
    std::string_view mark;
    std::string ObjectAssets::* file;
    std::string_view missing;
};
constexpr std::array kPlaceholders{
    Placeholder{.mark = "{font}",
                .file = &ObjectAssets::font,
                .missing = "The project has no font: put one in the assets (manual: Text and fonts)"},
    Placeholder{
        .mark = "{image}", .file = &ObjectAssets::image, .missing = "The project has no image: put one in the assets"},
    Placeholder{.mark = "{effect}",
                .file = &ObjectAssets::effect,
                .missing = "The project has no particle effect: make one in the Particles panel"},
};

/// @return The name of the component @p line of a capsule file gives, without its `?`; "" for another line.
std::string_view componentOf(std::string_view line) {
    if (line.starts_with('?')) {
        line.remove_prefix(1);
    }
    const std::size_t end = line.find(" = ");
    return line.starts_with('[') || end == std::string_view::npos ? std::string_view{} : line.substr(0, end);
}

/// @return The plugin that has @p component; "" if it is none of the engine's known here.
std::string_view pluginOf(std::string_view component) {
    const std::span<const std::pair<std::string_view, std::string_view>> plugins{kPluginOf};
    const auto found = std::ranges::find(plugins, component, &std::pair<std::string_view, std::string_view>::first);
    if (found != plugins.end()) {
        return found->second;
    }
    return component.starts_with("aylo.Ui") ? std::string_view{"aylo.Ui"} : std::string_view{};
}

/// @return The components of @p nodes, not those marked `?`, that @p components has not.
std::vector<std::string_view> missingComponents(std::string_view nodes, const ecs::Components& components) {
    std::vector<std::string_view> missing;
    for (const auto part : std::views::split(nodes, '\n')) {
        const std::string_view line{part};
        const std::string_view component = componentOf(line);
        if (!component.empty() && !line.starts_with('?') && !components.find(component)) {
            missing.push_back(component);
        }
    }
    return missing;
}

/// @return Why a component of @p nodes, not one marked `?`, does not exist in @p components.
std::optional<std::string> missingComponent(std::string_view nodes, const ecs::Components& components) {
    const std::vector<std::string_view> missing = missingComponents(nodes, components);
    if (missing.empty()) {
        return std::nullopt;
    }
    const std::string_view plugin = pluginOf(missing.front());
    return std::format("{} needs the plugin {}: list it in engine.settings.plugins, in project.luau", missing.front(),
                       plugin.empty() ? "that has it" : plugin);
}

/// @return The plugins to add for @p nodes to exist, each once; none if one of them is not known here.
std::vector<std::string> pluginsFor(std::string_view nodes, const ecs::Components& components) {
    std::vector<std::string> plugins;
    for (const std::string_view component : missingComponents(nodes, components)) {
        const std::string_view plugin = pluginOf(component);
        if (plugin.empty()) {
            return {};
        }
        if (std::ranges::find(plugins, plugin) == plugins.end()) {
            plugins.emplace_back(plugin);
        }
    }
    return plugins;
}

/// @return What a file of the kind @p kind becomes when it is dropped in @p where; null: nothing.
const AssetTemplate* templateOf(AssetKind kind, ObjectWorld where) {
    const AssetTemplate* chosen = nullptr;
    for (const AssetTemplate& candidate : kAssetObjects) {
        if (candidate.kind == kind && (chosen == nullptr || candidate.world == where)) {
            chosen = &candidate;
        }
    }
    return chosen;
}

/// @return @p text as a string of a capsule file.
std::string quote(std::string_view text) {
    std::string quoted{"\""};
    for (const char character : text) {
        if (character == '"' || character == '\\') {
            quoted += '\\';
        }
        quoted += character;
    }
    return quoted + '"';
}

/// @brief Replaces every @p mark of @p text by @p value.
void fill(std::string& text, std::string_view mark, const std::string& value) {
    for (std::size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at + value.size())) {
        text.replace(at, mark.size(), value);
    }
}

/// @return The capsule @p nodes describes, without the components marked `?` that @p components lacks.
capsule::Capsule readNodes(std::string_view nodes, const ecs::Components& components, capsule::Capsules& capsules) {
    std::string text{kHeader};
    for (const auto part : std::views::split(nodes, '\n')) {
        std::string_view line{part};
        if (line.starts_with('?')) {
            if (!components.find(componentOf(line))) {
                continue;
            }
            line.remove_prefix(1);
        }
        text += line;
        text += '\n';
    }
    return capsule::format::readCapsule(kObjectPath, text, components, capsules);
}
}  // namespace

std::span<const ObjectTemplate> getObjectTemplates() noexcept { return kObjects; }

const ObjectTemplate& getCanvasTemplate() noexcept { return kCanvas; }

bool isFontFile(const std::filesystem::path& file) {
    if (file.extension() != ".json") {
        return false;
    }
    std::error_code error;
    if (!std::filesystem::exists(std::filesystem::path{file}.replace_extension(".png"), error)) {
        return false;
    }
    std::ifstream stream{file, std::ios::binary};
    const std::string text{std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
    return text.contains("\"glyphs\"") && text.contains("\"metrics\"");
}

ObjectAssets findObjectAssets(const std::filesystem::path& assets) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator entry{assets, error}, end; !error && entry != end;
         entry.increment(error)) {
        if (entry->is_regular_file(error)) {
            files.push_back(entry->path());
        }
    }
    std::ranges::sort(files);
    ObjectAssets found;
    // The image of a font is not one to draw: the fonts first.
    std::vector<std::filesystem::path> atlases;
    for (const std::filesystem::path& file : files) {
        if (isFontFile(file)) {
            atlases.push_back(std::filesystem::path{file}.replace_extension(".png"));
            if (found.font.empty()) {
                found.font = file.lexically_relative(assets).generic_string();
            }
        }
    }
    for (const std::filesystem::path& file : files) {
        const std::string relative = file.lexically_relative(assets).generic_string();
        const AssetKind kind = panels::kindOf(relative, false);
        if (kind == AssetKind::kImage && found.image.empty() && std::ranges::find(atlases, file) == atlases.end()) {
            found.image = relative;
        } else if (kind == AssetKind::kParticles && found.effect.empty()) {
            found.effect = relative;
        }
    }
    return found;
}

std::vector<std::string> findMissingPlugins(const ObjectTemplate& object, const ecs::Components& components) {
    return pluginsFor(object.nodes, components);
}

std::vector<std::string> findMissingPlugins(std::string_view path, const ecs::Components& components,
                                            ObjectWorld where) {
    const AssetTemplate* made = templateOf(panels::kindOf(path, false), where);
    return made == nullptr ? std::vector<std::string>{} : pluginsFor(made->nodes, components);
}

std::optional<std::string> whyNoAsset(const ObjectTemplate& object, const ObjectAssets& assets) {
    for (const Placeholder& placeholder : kPlaceholders) {
        if (object.nodes.contains(placeholder.mark) && (assets.*placeholder.file).empty()) {
            return std::string{placeholder.missing};
        }
    }
    return std::nullopt;
}

std::optional<std::string> whyUnavailable(const ObjectTemplate& object, const ecs::Components& components,
                                          const ObjectAssets& assets) {
    if (std::optional<std::string> missing = missingComponent(object.nodes, components)) {
        return missing;
    }
    return whyNoAsset(object, assets);
}

capsule::Capsule makeObject(const ObjectTemplate& object, const ecs::Components& components,
                            capsule::Capsules& capsules, const ObjectAssets& assets) {
    if (const std::optional<std::string> missing = whyUnavailable(object, components, assets)) {
        throw capsule::exceptions::CapsuleException{*missing};
    }
    std::string nodes{object.nodes};
    for (const Placeholder& placeholder : kPlaceholders) {
        fill(nodes, placeholder.mark, quote(assets.*placeholder.file));
    }
    return readNodes(nodes, components, capsules);
}

std::expected<AssetObject, std::string> makeAssetObject(std::string_view path, const ecs::Components& components,
                                                        capsule::Capsules& capsules, ObjectWorld where) {
    const AssetKind kind = panels::kindOf(path, false);
    const AssetTemplate* chosen = templateOf(kind, where);
    const std::string file{path};
    if (kind == AssetKind::kMaterial) {
        return std::unexpected{std::format("Drop '{}' on a node with a model: a material is not an object", file)};
    }
    if (chosen == nullptr) {
        return std::unexpected{
            std::format("'{}' cannot be placed in a scene: a capsule, a model, an image, a particle "
                        "effect or a sound can",
                        file)};
    }
    if (std::optional<std::string> missing = missingComponent(chosen->nodes, components)) {
        return std::unexpected{std::move(*missing)};
    }
    std::string nodes{chosen->nodes};
    fill(nodes, "{file}", quote(path));
    AssetObject object{.nodes = readNodes(nodes, components, capsules), .world = chosen->world};
    static_cast<void>(renameNode(object.nodes, 1, std::filesystem::path{file}.stem().string()));
    return object;
}

bool setMaterial(capsule::CapsuleNode& node, ecs::Components& components, capsule::Capsules& capsules,
                 std::string_view path) {
    const auto* renderer = node.values.get<plugins::mesh::MeshRenderer>(components);
    if (renderer == nullptr) {
        return false;
    }
    plugins::mesh::MeshRenderer changed = *renderer;
    changed.material = core::asset::AssetId::fromPath(std::string{path});
    capsules.rememberAssetPath(changed.material, std::string{path});
    node.values.set(components, std::move(changed));
    return true;
}

bool isUiNode(const capsule::CapsuleNode& node, const ecs::Components& components) {
    const std::optional<ecs::ComponentId> component = components.find(kUiNode);
    return component && node.values.has(*component);
}

std::uint32_t findCanvas(capsule::Capsule& capsule, const ecs::Components& components, capsule::Capsules& capsules,
                         std::uint32_t parent) {
    const auto nodeAt = [&capsule](std::uint32_t index) -> const capsule::CapsuleNode& {
        return *std::next(capsule.getNodes().begin(), index);
    };
    if (isUiNode(nodeAt(parent), components)) {
        return parent;
    }
    for (const std::uint32_t child : childrenOf(capsule, parent)) {
        if (nodeAt(child).name == kCanvasName && isUiNode(nodeAt(child), components)) {
            return child;
        }
    }
    return pasteNodes(capsule, components, makeObject(kCanvas, components, capsules, {}), parent).front();
}

}  // namespace aylo::editor::scene
