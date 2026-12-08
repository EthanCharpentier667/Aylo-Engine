/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ParticleFile
*/

#include "plugins/particle/ParticleFile.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "aylo/contract/renderer/drawing/BlendMode.hpp"
#include "aylo/contract/renderer/math/Rect.hpp"
#include "aylo/contract/renderer/particle/Particle.hpp"
#include "aylo/contract/renderer/particle/ParticleCurve.hpp"
#include "aylo/contract/renderer/particle/ParticleSystemDesc.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/particle/ParticleEffect.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/MaterialFile.hpp"

namespace aylo::plugins::particle {
namespace {
namespace renderer = contract::renderer;
using core::asset::exceptions::AssetLoadException;
using Json = nlohmann::ordered_json;

/// @throws AssetLoadException Naming @p path and saying @p what.
[[noreturn]] void fail(std::string_view path, std::string_view what) {
    throw AssetLoadException{std::format("ParticleEffect '{}': {}", path, what)};
}

/// @brief One name a file gives a value of an option.
template <typename Value>
struct Choice {
    std::string_view name;  ///< As the file writes it.
    Value value;            ///< What it means.
};

constexpr std::array<Choice<renderer::ParticleSimulation>, 3> kSimulations{
    {{.name = "auto", .value = renderer::ParticleSimulation::kAuto},
     {.name = "gpu", .value = renderer::ParticleSimulation::kGpu},
     {.name = "cpu", .value = renderer::ParticleSimulation::kCpu}}};
constexpr std::array<Choice<renderer::ParticleSpace>, 2> kSpaces{
    {{.name = "world", .value = renderer::ParticleSpace::kWorld},
     {.name = "local", .value = renderer::ParticleSpace::kLocal}}};
constexpr std::array<Choice<renderer::BlendMode>, 3> kBlends{
    {{.name = "additive", .value = renderer::BlendMode::kAdditive},
     {.name = "alpha", .value = renderer::BlendMode::kAlpha},
     {.name = "cutout", .value = renderer::BlendMode::kCutout}}};
constexpr std::array<Choice<renderer::ParticleAlignment>, 2> kAlignments{
    {{.name = "fixed", .value = renderer::ParticleAlignment::kFixed},
     {.name = "velocity", .value = renderer::ParticleAlignment::kVelocity}}};

/// @return The value @p value names among @p choices, for the key @p key.
template <typename Value, std::size_t Count>
Value choose(const Json& value, std::string_view key, const std::array<Choice<Value>, Count>& choices,
             std::string_view path) {
    std::string expected;
    if (value.is_string()) {
        const auto name = value.get<std::string>();
        for (const Choice<Value>& choice : choices) {
            if (choice.name == name) {
                return choice.value;
            }
        }
    }
    for (const Choice<Value>& choice : choices) {
        expected += std::format("{}\"{}\"", expected.empty() ? "" : ", ", choice.name);
    }
    fail(path, std::format("'{}' must be one of {}", key, expected));
}

/// @return The name @p value has among @p choices.
template <typename Value, std::size_t Count>
std::string_view nameOf(Value value, const std::array<Choice<Value>, Count>& choices) {
    for (const Choice<Value>& choice : choices) {
        if (choice.value == value) {
            return choice.name;
        }
    }
    return choices.front().name;
}

float number(const Json& value, std::string_view key, std::string_view path) {
    if (!value.is_number()) {
        fail(path, std::format("'{}' must be a number", key));
    }
    return value.get<float>();
}

std::uint32_t count(const Json& value, std::string_view key, std::string_view path) {
    if (!value.is_number_unsigned()) {
        fail(path, std::format("'{}' must be a whole number, 0 or more", key));
    }
    return value.get<std::uint32_t>();
}

bool boolean(const Json& value, std::string_view key, std::string_view path) {
    if (!value.is_boolean()) {
        fail(path, std::format("'{}' must be true or false", key));
    }
    return value.get<bool>();
}

std::string pathValue(const Json& value, std::string_view key, std::string_view path) {
    if (!value.is_string()) {
        fail(path, std::format("'{}' must be a path", key));
    }
    return value.get<std::string>();
}

glm::vec2 vec2(const Json& value, std::string_view key, std::string_view path) {
    if (!value.is_array() || value.size() != 2 || !value.at(0).is_number() || !value.at(1).is_number()) {
        fail(path, std::format("'{}' must be 2 numbers [x, y]", key));
    }
    return {value.at(0).get<float>(), value.at(1).get<float>()};
}

glm::vec4 color(const Json& value, std::string_view key, std::string_view path) {
    if (!value.is_array() || value.size() < 3 || value.size() > 4) {
        fail(path, std::format("'{}' must be a colour [r, g, b] or [r, g, b, a]", key));
    }
    std::array<float, 4> read{1.0F, 1.0F, 1.0F, 1.0F};
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (!value.at(index).is_number()) {
            fail(path, std::format("'{}': a colour's components must be numbers", key));
        }
        read.at(index) = value.at(index).get<float>();
    }
    return {read.at(0), read.at(1), read.at(2), read.at(3)};
}

/// @brief Checks @p value is an object whose keys are among @p known.
template <std::size_t Count>
void object(const Json& value, std::string_view key, const std::array<std::string_view, Count>& known,
            std::string_view path) {
    if (!value.is_object()) {
        fail(path, std::format("'{}' must be an object", key));
    }
    for (const auto& [name, field] : value.items()) {
        bool found = false;
        for (const std::string_view one : known) {
            found = found || one == name;
        }
        if (!found) {
            fail(path, std::format("'{}': unknown key '{}'", key, name));
        }
    }
}

renderer::Range range(const Json& value, std::string_view key, std::string_view path) {
    if (value.is_number()) {
        const auto both = value.get<float>();
        return {.min = both, .max = both};
    }
    object(value, key, std::array<std::string_view, 2>{"min", "max"}, path);
    if (!value.contains("min") || !value.contains("max")) {
        fail(path, std::format(R"('{}' must be a number or {{ "min", "max" }})", key));
    }
    return {.min = number(value.at("min"), key, path), .max = number(value.at("max"), key, path)};
}

renderer::EmitterShape shape(const Json& value, std::string_view path) {
    std::string type;
    if (value.is_string()) {
        type = value.get<std::string>();
    } else {
        object(value, "shape", std::array<std::string_view, 4>{"type", "radius", "edgeOnly", "size"}, path);
        type = value.contains("type") ? pathValue(value.at("type"), "shape", path) : std::string{};
    }
    const auto field = [&](const char* name) { return value.is_object() && value.contains(name); };
    if (type == "point") {
        return renderer::PointShape{};
    }
    if (type == "circle") {
        return renderer::CircleShape{.radius = field("radius") ? number(value.at("radius"), "radius", path) : 0.0F,
                                     .edgeOnly = field("edgeOnly") && boolean(value.at("edgeOnly"), "edgeOnly", path)};
    }
    if (type == "rect") {
        return renderer::RectShape{.size = field("size") ? vec2(value.at("size"), "size", path) : glm::vec2{0.0F}};
    }
    fail(path, R"('shape' must be "point", "circle" or "rect", or { "type" = one of them })");
}

std::vector<renderer::ParticleBurst> bursts(const Json& value, std::string_view path) {
    if (!value.is_array()) {
        fail(path, "'bursts' must be a list");
    }
    std::vector<renderer::ParticleBurst> read;
    for (const Json& one : value) {
        object(one, "bursts", std::array<std::string_view, 4>{"time", "count", "cycles", "interval"}, path);
        if (!one.contains("count")) {
            fail(path, "a burst needs a 'count'");
        }
        renderer::ParticleBurst burst{.count = count(one.at("count"), "count", path)};
        if (one.contains("time")) {
            burst.time = number(one.at("time"), "time", path);
        }
        if (one.contains("cycles")) {
            burst.cycles = count(one.at("cycles"), "cycles", path);
        }
        if (one.contains("interval")) {
            burst.interval = number(one.at("interval"), "interval", path);
        }
        read.push_back(burst);
    }
    return read;
}

renderer::Gradient gradient(const Json& value, std::string_view path) {
    if (!value.is_array()) {
        fail(path, R"('colorOverLife' must be a list of { "t", "color" })");
    }
    renderer::Gradient read;
    for (const Json& one : value) {
        object(one, "colorOverLife", std::array<std::string_view, 2>{"t", "color"}, path);
        if (!one.contains("t") || !one.contains("color")) {
            fail(path, "a 'colorOverLife' key needs a 't' and a 'color'");
        }
        read.keys.push_back(renderer::GradientKey{.t = number(one.at("t"), "t", path),
                                                  .value = color(one.at("color"), "colorOverLife", path)});
    }
    return read;
}

renderer::Curve curve(const Json& value, std::string_view key, std::string_view path) {
    if (!value.is_array()) {
        fail(path, std::format(R"('{}' must be a list of {{ "t", "value" }})", key));
    }
    renderer::Curve read;
    for (const Json& one : value) {
        object(one, key, std::array<std::string_view, 2>{"t", "value"}, path);
        if (!one.contains("t") || !one.contains("value")) {
            fail(path, std::format("a '{}' key needs a 't' and a 'value'", key));
        }
        read.keys.push_back(
            renderer::CurveKey{.t = number(one.at("t"), "t", path), .value = number(one.at("value"), "value", path)});
    }
    return read;
}

void source(const Json& value, ParticleEffect& effect, std::string_view path) {
    object(value, "source", std::array<std::string_view, 2>{"position", "size"}, path);
    const glm::vec2 position =
        value.contains("position") ? vec2(value.at("position"), "position", path) : glm::vec2{0.0F};
    const glm::vec2 size = value.contains("size") ? vec2(value.at("size"), "size", path) : glm::vec2{0.0F};
    effect.source = renderer::math::Rect{position, size};
}

void flipbook(const Json& value, ParticleEffect& effect, std::string_view path) {
    object(value, "flipbook", std::array<std::string_view, 4>{"columns", "rows", "frames", "cycles"}, path);
    renderer::ParticleFlipbook& book = effect.flipbook;
    if (value.contains("columns")) {
        book.columns = count(value.at("columns"), "columns", path);
    }
    if (value.contains("rows")) {
        book.rows = count(value.at("rows"), "rows", path);
    }
    if (value.contains("frames")) {
        book.frameCount = count(value.at("frames"), "frames", path);
    }
    if (value.contains("cycles")) {
        book.cycles = number(value.at("cycles"), "cycles", path);
    }
}

/// @brief Reads the key @p key of the description; false if it is not one.
bool readDesc(std::string_view key, const Json& value, renderer::ParticleSystemDesc& desc, std::string_view path) {
    static constexpr std::array<std::pair<std::string_view, renderer::Range renderer::ParticleSystemDesc::*>, 6>
        kRanges{{{"lifetime", &renderer::ParticleSystemDesc::lifetime},
                 {"speed", &renderer::ParticleSystemDesc::speed},
                 {"angle", &renderer::ParticleSystemDesc::angle},
                 {"rotation", &renderer::ParticleSystemDesc::rotation},
                 {"angularVelocity", &renderer::ParticleSystemDesc::angularVelocity},
                 {"size", &renderer::ParticleSystemDesc::size}}};
    for (const auto& [name, member] : kRanges) {
        if (key == name) {
            desc.*member = range(value, key, path);
            return true;
        }
    }
    if (key == "simulation") {
        desc.simulation = choose(value, key, kSimulations, path);
    } else if (key == "capacity") {
        desc.capacity = count(value, key, path);
    } else if (key == "space") {
        desc.space = choose(value, key, kSpaces, path);
    } else if (key == "sortByAge") {
        desc.sortByAge = boolean(value, key, path);
    } else if (key == "rate") {
        desc.rate = number(value, key, path);
    } else if (key == "duration") {
        desc.duration = number(value, key, path);
    } else if (key == "loop") {
        desc.loop = boolean(value, key, path);
    } else if (key == "bursts") {
        desc.bursts = bursts(value, path);
    } else if (key == "shape") {
        desc.shape = shape(value, path);
    } else if (key == "color") {
        desc.color = color(value, key, path);
    } else if (key == "gravity") {
        desc.gravity = vec2(value, key, path);
    } else if (key == "drag") {
        desc.drag = number(value, key, path);
    } else if (key == "colorOverLife") {
        desc.colorOverLife = gradient(value, path);
    } else if (key == "sizeOverLife") {
        desc.sizeOverLife = curve(value, key, path);
    } else if (key == "speedOverLife") {
        desc.speedOverLife = curve(value, key, path);
    } else {
        return false;
    }
    return true;
}

/// @return @p value as JSON, written as short as it reads back (0.1, not 0.10000000149011612).
Json shortest(float value) {
    return Json(std::stod(std::format("{}", value)));  // NOLINT(modernize-return-braced-init-list): {} makes an array
}

Json writeRange(const renderer::Range& range) {
    if (range.min == range.max) {
        return shortest(range.min);
    }
    return Json{{"min", shortest(range.min)}, {"max", shortest(range.max)}};
}

Json writeVec2(glm::vec2 value) { return Json::array({shortest(value.x), shortest(value.y)}); }

Json writeColor(const renderer::Color& value) {
    return Json::array({shortest(value.x), shortest(value.y), shortest(value.z), shortest(value.w)});
}

bool sameRange(const renderer::Range& first, const renderer::Range& second) {
    return first.min == second.min && first.max == second.max;
}

Json writeShape(const renderer::EmitterShape& shape) {
    if (const auto* circle = std::get_if<renderer::CircleShape>(&shape)) {
        Json written{{"type", "circle"}, {"radius", shortest(circle->radius)}};
        if (circle->edgeOnly) {
            written.emplace("edgeOnly", true);
        }
        return written;
    }
    if (const auto* rect = std::get_if<renderer::RectShape>(&shape)) {
        return Json{{"type", "rect"}, {"size", writeVec2(rect->size)}};
    }
    return Json("point");  // NOLINT(modernize-return-braced-init-list): {} would make an array
}

void writeDesc(const renderer::ParticleSystemDesc& desc, Json& root) {
    const renderer::ParticleSystemDesc defaults;
    if (desc.simulation != defaults.simulation) {
        root.emplace("simulation", nameOf(desc.simulation, kSimulations));
    }
    if (desc.capacity != defaults.capacity) {
        root.emplace("capacity", desc.capacity);
    }
    if (desc.space != defaults.space) {
        root.emplace("space", nameOf(desc.space, kSpaces));
    }
    if (desc.sortByAge) {
        root.emplace("sortByAge", true);
    }
    root.emplace("rate", shortest(desc.rate));
    root.emplace("duration", shortest(desc.duration));
    root.emplace("loop", desc.loop);
    if (!desc.bursts.empty()) {
        Json list = Json::array();
        for (const renderer::ParticleBurst& burst : desc.bursts) {
            list.push_back(Json{{"time", shortest(burst.time)},
                                {"count", burst.count},
                                {"cycles", burst.cycles},
                                {"interval", shortest(burst.interval)}});
        }
        root.emplace("bursts", std::move(list));
    }
    if (!std::holds_alternative<renderer::PointShape>(desc.shape)) {
        root.emplace("shape", writeShape(desc.shape));
    }
    root.emplace("lifetime", writeRange(desc.lifetime));
    root.emplace("speed", writeRange(desc.speed));
    if (!sameRange(desc.angle, defaults.angle)) {
        root.emplace("angle", writeRange(desc.angle));
    }
    if (!sameRange(desc.rotation, defaults.rotation)) {
        root.emplace("rotation", writeRange(desc.rotation));
    }
    if (!sameRange(desc.angularVelocity, defaults.angularVelocity)) {
        root.emplace("angularVelocity", writeRange(desc.angularVelocity));
    }
    root.emplace("size", writeRange(desc.size));
    root.emplace("color", writeColor(desc.color));
    if (desc.gravity != defaults.gravity) {
        root.emplace("gravity", writeVec2(desc.gravity));
    }
    if (desc.drag != defaults.drag) {
        root.emplace("drag", shortest(desc.drag));
    }
    if (!desc.colorOverLife.keys.empty()) {
        Json keys = Json::array();
        for (const renderer::GradientKey& key : desc.colorOverLife.keys) {
            keys.push_back(Json{{"t", shortest(key.t)}, {"color", writeColor(key.value)}});
        }
        root.emplace("colorOverLife", std::move(keys));
    }
    const auto writeCurve = [&root](std::string_view name, const renderer::Curve& curve) {
        if (curve.keys.empty()) {
            return;
        }
        Json keys = Json::array();
        for (const renderer::CurveKey& key : curve.keys) {
            keys.push_back(Json{{"t", shortest(key.t)}, {"value", shortest(key.value)}});
        }
        root.emplace(name, std::move(keys));
    };
    writeCurve("sizeOverLife", desc.sizeOverLife);
    writeCurve("speedOverLife", desc.speedOverLife);
}
}  // namespace

ParticleFile ParticleFile::parse(std::string_view text, std::string_view path) {
    const Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        fail(path, "not a JSON object");
    }
    ParticleFile file;
    for (const auto& [key, value] : root.items()) {
        if (readDesc(key, value, file.effect.desc, path)) {
            continue;
        }
        if (key == "texture") {
            file.texture = pathValue(value, key, path);
        } else if (key == "material") {
            file.material = pathValue(value, key, path);
        } else if (key == "source") {
            source(value, file.effect, path);
        } else if (key == "blend") {
            file.effect.blend = choose(value, key, kBlends, path);
        } else if (key == "alignment") {
            file.effect.alignment = choose(value, key, kAlignments, path);
        } else if (key == "stretch") {
            file.effect.stretch = number(value, key, path);
        } else if (key == "flipbook") {
            flipbook(value, file.effect, path);
        } else {
            fail(path, std::format("unknown key '{}' (the fields of engine.assets.particle, without 'name')", key));
        }
    }
    return file;
}

std::string ParticleFile::write() const {
    Json root = Json::object();
    if (!texture.empty()) {
        root.emplace("texture", texture);
    }
    const ParticleEffect defaults;
    if (effect.source.getWidth() != 0.0F || effect.source.getHeight() != 0.0F || effect.source.getX() != 0.0F ||
        effect.source.getY() != 0.0F) {
        root.emplace("source", Json{{"position", writeVec2({effect.source.getX(), effect.source.getY()})},
                                    {"size", writeVec2({effect.source.getWidth(), effect.source.getHeight()})}});
    }
    root.emplace("blend", nameOf(effect.blend, kBlends));
    if (effect.alignment != defaults.alignment) {
        root.emplace("alignment", nameOf(effect.alignment, kAlignments));
    }
    if (effect.stretch != defaults.stretch) {
        root.emplace("stretch", shortest(effect.stretch));
    }
    if (!(effect.flipbook == defaults.flipbook)) {
        root.emplace("flipbook", Json{{"columns", effect.flipbook.columns},
                                      {"rows", effect.flipbook.rows},
                                      {"frames", effect.flipbook.frameCount},
                                      {"cycles", shortest(effect.flipbook.cycles)}});
    }
    if (!material.empty()) {
        root.emplace("material", material);
    }
    writeDesc(effect.desc, root);
    return root.dump(2) + "\n";
}

ParticleFile describeParticleEffect(const ParticleEffect& effect, const graphics::TextureAssets& textures,
                                    const shader::MaterialAssets& materials) {
    ParticleFile file{.effect = effect, .texture = {}, .material = {}};
    file.effect.texture = {};
    file.effect.material = {};
    if (const graphics::TextureAssets::Entry* image = textures.get(effect.texture)) {
        file.texture = image->path;
    }
    if (const shader::MaterialAssets::Entry* material = materials.getEntry(effect.material)) {
        file.material = material->path;
    }
    return file;
}

ParticleFileLoader::ParticleFileLoader(graphics::TextureAssets* textures, shader::ShaderAssets* shaders,
                                       shader::MaterialAssets* materials)
    : _textures{textures}, _shaders{shaders}, _materials{materials} {}

ParticleEffect ParticleFileLoader::load(std::string_view text, const std::filesystem::path& path) const {
    ParticleFile file = ParticleFile::parse(text, path.generic_string());
    if (!file.texture.empty()) {
        file.effect.texture = _textures->load(file.texture);
    }
    if (!file.material.empty()) {
        file.effect.material = shader::loadMaterialFile(file.material, *_shaders, *_materials, *_textures);
    }
    return file.effect;
}

}  // namespace aylo::plugins::particle
