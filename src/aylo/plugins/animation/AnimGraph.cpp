/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AnimGraph
*/

#include "plugins/animation/AnimGraph.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/BlendSpace.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/animation/exceptions/AnimGraphException.hpp"

namespace aylo::plugins::animation {
namespace {
using core::asset::AssetId;

/// @brief What a token is.
enum class TokenKind : std::uint8_t { kEnd, kPunctuation, kName, kString, kNumber };

/// @brief A token of the file, where it starts.
struct Token {
    TokenKind kind{TokenKind::kEnd};
    std::string text;      ///< The punctuation, the name, the number's characters or the string's value.
    std::size_t line = 1;  ///< From 1.
    std::size_t column = 1;
};

/// @return The character the escape `\` @p escaped stands for: a new line, a tab, or itself.
char unescaped(char escaped) {
    switch (escaped) {
        case 'n':
            return '\n';
        case 't':
            return '\t';
        default:
            return escaped;
    }
}

/// @brief Throws an AnimGraphException about @p token of the file @p path.
[[noreturn]] void fail(std::string_view path, const Token& token, std::string_view what) {
    throw exceptions::AnimGraphException{std::format("{}:{}:{}: {}", path, token.line, token.column, what)};
}

/// @brief Cuts a file into tokens, as the capsule files are (docs/CapsuleFormat.md, lexical rules).
class Lexer {
  public:
    Lexer(std::string_view text, std::string_view path) : _text{text}, _path{path} {}

    /// @return Every token, the last of kind kEnd.
    std::vector<Token> tokens() {
        std::vector<Token> tokens{next()};
        while (tokens.back().kind != TokenKind::kEnd) {
            tokens.push_back(next());
        }
        return tokens;
    }

  private:
    [[nodiscard]] bool atEnd() const { return _at >= _text.size(); }
    [[nodiscard]] char peek() const { return _text.at(_at); }

    char advance() {
        const char read = _text.at(_at++);
        if (read == '\n') {
            ++_line;
            _column = 1;
        } else {
            ++_column;
        }
        return read;
    }

    void skipBlanks() {
        while (!atEnd()) {
            if (peek() == '#') {
                while (!atEnd() && peek() != '\n') {
                    advance();
                }
            } else if (std::isspace(static_cast<unsigned char>(peek())) != 0) {
                advance();
            } else {
                return;
            }
        }
    }

    Token next() {
        skipBlanks();
        Token token{.kind = TokenKind::kEnd, .text = {}, .line = _line, .column = _column};
        if (atEnd()) {
            return token;
        }
        const char first = peek();
        if (std::string_view{"[]{}=,"}.contains(first)) {
            token.kind = TokenKind::kPunctuation;
            token.text = std::string(1, advance());
        } else if (first == '"') {
            token.kind = TokenKind::kString;
            token.text = string(token);
        } else if (std::isalpha(static_cast<unsigned char>(first)) != 0 || first == '_') {
            token.kind = TokenKind::kName;
            token.text = word(token, [](char letter) {
                return std::isalnum(static_cast<unsigned char>(letter)) != 0 || letter == '_' || letter == '.';
            });
        } else if (std::isdigit(static_cast<unsigned char>(first)) != 0 || first == '-' || first == '+') {
            token.kind = TokenKind::kNumber;
            token.text = word(token, [](char letter) {
                return std::isalnum(static_cast<unsigned char>(letter)) != 0 || letter == '.' || letter == '-' ||
                       letter == '+';
            });
        } else {
            fail(_path, token, std::format("unexpected character '{}'", first));
        }
        return token;
    }

    template <typename Keep>
    std::string word(const Token& /*start*/, Keep keep) {
        std::string text;
        while (!atEnd() && keep(peek())) {
            text += advance();
        }
        return text;
    }

    std::string string(const Token& start) {
        advance();  // the opening quote
        std::string text;
        while (true) {
            if (atEnd() || peek() == '\n') {
                fail(_path, start, "a string ends on its line, with \"");
            }
            const char read = advance();
            if (read == '"') {
                return text;
            }
            if (read == '\\' && !atEnd() && peek() != '\n') {
                text += unescaped(advance());
            } else {
                text += read;
            }
        }
    }

    std::string_view _text;
    std::string_view _path;
    std::size_t _at = 0;
    std::size_t _line = 1;
    std::size_t _column = 1;
};

/// @brief `name = value`, an attribute of a section or a field of an entry.
struct Attribute {
    Token name;
    Token value;
};

/// @brief `name = { fields }`, under a section.
struct Entry {
    Token name;
    std::vector<Attribute> fields;
};

/// @brief `[name attributes]` and its entries.
struct Section {
    Token name;
    std::vector<Attribute> attributes;
    std::vector<Entry> entries;
};

/// @brief Reads the sections of a file from its tokens.
class Parser {
  public:
    Parser(std::vector<Token> tokens, std::string_view path) : _tokens{std::move(tokens)}, _path{path} {}

    std::vector<Section> sections() {
        std::vector<Section> sections;
        while (current().kind != TokenKind::kEnd) {
            sections.push_back(section());
        }
        return sections;
    }

  private:
    [[nodiscard]] const Token& current() const { return _tokens.at(_at); }
    [[nodiscard]] bool isPunctuation(std::string_view text) const {
        return current().kind == TokenKind::kPunctuation && current().text == text;
    }

    Token take() { return _tokens.at(_at++); }

    void expect(std::string_view text, std::string_view what) {
        if (!isPunctuation(text)) {
            fail(_path, current(), std::format("expected {}", what));
        }
        ++_at;
    }

    Token name(std::string_view what) {
        if (current().kind != TokenKind::kName) {
            fail(_path, current(), std::format("expected {}", what));
        }
        return take();
    }

    Attribute attribute(std::string_view what) {
        Attribute read{.name = name(what), .value = {}};
        expect("=", std::format("'=' after '{}'", read.name.text));
        const TokenKind kind = current().kind;
        if (kind != TokenKind::kName && kind != TokenKind::kString && kind != TokenKind::kNumber) {
            fail(_path, current(), std::format("expected the value of '{}'", read.name.text));
        }
        read.value = take();
        return read;
    }

    Entry entry() {
        Entry read{.name = name("a section '[' or an entry name"), .fields = {}};
        expect("=", std::format("'=' after '{}'", read.name.text));
        expect("{", std::format("'{{' to open the fields of '{}'", read.name.text));
        while (!isPunctuation("}")) {
            read.fields.push_back(attribute("a field name"));
            if (!isPunctuation(",")) {
                break;
            }
            ++_at;
        }
        expect("}", std::format("',' or '}}' in the fields of '{}'", read.name.text));
        return read;
    }

    Section section() {
        expect("[", "a section, as [state name=\"idle\"]");
        Section read{.name = name("the section's kind"), .attributes = {}, .entries = {}};
        while (!isPunctuation("]")) {
            read.attributes.push_back(attribute("an attribute or ']'"));
        }
        ++_at;
        while (current().kind != TokenKind::kEnd && !isPunctuation("[")) {
            read.entries.push_back(entry());
        }
        return read;
    }

    std::vector<Token> _tokens;
    std::string_view _path;
    std::size_t _at = 0;
};

/// @return @p names as `'a', 'b'`.
std::string quoted(std::initializer_list<std::string_view> names) {
    std::string text;
    for (const std::string_view name : names) {
        text += std::format("{}'{}'", text.empty() ? "" : ", ", name);
    }
    return text;
}

/// @brief The attributes of a section or the fields of an entry, read by name once each.
class Fields {
  public:
    Fields(const std::vector<Attribute>& attributes, std::string_view path, std::string_view owner,
           std::initializer_list<std::string_view> known)
        : _attributes{&attributes}, _path{path} {
        for (std::size_t index = 0; index < attributes.size(); ++index) {
            const Token& name = attributes.at(index).name;
            if (std::ranges::find(known, name.text) == known.end()) {
                fail(path, name, std::format("unknown '{}' of {}, expected {}", name.text, owner, quoted(known)));
            }
            for (std::size_t before = 0; before < index; ++before) {
                if (attributes.at(before).name.text == name.text) {
                    fail(path, name, std::format("'{}' is given twice", name.text));
                }
            }
        }
    }

    /// @return The value named @p name, or null.
    [[nodiscard]] const Token* find(std::string_view name) const {
        const auto found = std::ranges::find(
            *_attributes, name, [](const Attribute& read) -> const std::string& { return read.name.text; });
        return found != _attributes->end() ? &found->value : nullptr;
    }

    [[nodiscard]] std::optional<std::string> string(std::string_view name) const {
        const Token* value = find(name);
        if (value == nullptr) {
            return std::nullopt;
        }
        if (value->kind != TokenKind::kString) {
            fail(_path, *value, std::format("'{}' must be a string, in quotes", name));
        }
        return value->text;
    }

    [[nodiscard]] std::optional<float> number(std::string_view name) const {
        const Token* value = find(name);
        return value != nullptr ? std::optional{numberOf(*value, name)} : std::nullopt;
    }

    [[nodiscard]] std::optional<bool> boolean(std::string_view name) const {
        const Token* value = find(name);
        if (value == nullptr) {
            return std::nullopt;
        }
        if (value->kind != TokenKind::kName || (value->text != "true" && value->text != "false")) {
            fail(_path, *value, std::format("'{}' must be true or false", name));
        }
        return value->text == "true";
    }

    [[nodiscard]] float numberOf(const Token& value, std::string_view name) const {
        float number = 0.0F;
        const std::span<const char> all{value.text};
        const std::span<const char> digits = value.text.starts_with('+') ? all.subspan(1) : all;
        const char* end = std::to_address(digits.end());
        const auto [stop, error] = std::from_chars(digits.data(), end, number);
        if (value.kind != TokenKind::kNumber || error != std::errc{} || stop != end || !std::isfinite(number)) {
            fail(_path, value, std::format("'{}' must be a number", name));
        }
        return number;
    }

    /// @return The value named @p name; fails at @p where when it is missing.
    [[nodiscard]] std::string requiredString(std::string_view name, const Token& where, std::string_view owner) const {
        std::optional<std::string> value = string(name);
        if (!value || value->empty()) {
            fail(_path, where, std::format("{} needs a {}", owner, name));
        }
        return std::move(*value);
    }

  private:
    const std::vector<Attribute>* _attributes;  ///< Outlives this.
    std::string_view _path;
};

/// @return The type named by @p token.
ParameterType typeOf(const Token& token, std::string_view path) {
    static constexpr std::pair<std::string_view, ParameterType> kTypes[] = {// NOLINT(*-avoid-c-arrays)
                                                                            {"float", ParameterType::kFloat},
                                                                            {"int", ParameterType::kInt},
                                                                            {"bool", ParameterType::kBool},
                                                                            {"trigger", ParameterType::kTrigger}};
    for (const auto& [name, type] : kTypes) {
        if (token.kind == TokenKind::kName && token.text == name) {
            return type;
        }
    }
    fail(path, token, "'type' must be float, int, bool or trigger");
}

/// @brief Reads a `[parameter]` section into @p graph.
void readParameter(const Section& section, AnimGraph& graph) {
    const Fields fields{section.attributes, graph.path, "a parameter", {"name", "type", "default"}};
    GraphParameter parameter{.name = fields.requiredString("name", section.name, "a parameter"), .id = {}};
    if (graph.findParameter(parameter.name)) {
        fail(graph.path, section.name, std::format("a parameter '{}' is already declared", parameter.name));
    }
    parameter.id = AssetId::fromPath(std::filesystem::path{parameter.name});
    const Token* type = fields.find("type");
    if (type == nullptr) {
        fail(graph.path, section.name, std::format("the parameter '{}' needs a type", parameter.name));
    }
    parameter.type = typeOf(*type, graph.path);
    if (const Token* given = fields.find("default")) {
        if (parameter.type == ParameterType::kTrigger) {
            fail(graph.path, *given, "a trigger has no default: it starts unset");
        }
        if (parameter.type == ParameterType::kBool) {
            parameter.defaultValue = fields.boolean("default").value_or(false) ? 1.0F : 0.0F;
        } else {
            parameter.defaultValue = fields.numberOf(*given, "default");
            if (parameter.type == ParameterType::kInt && std::trunc(parameter.defaultValue) != parameter.defaultValue) {
                fail(graph.path, *given, "the default of an int must be a whole number");
            }
        }
    }
    graph.parameters.push_back(std::move(parameter));
}

/// @return The file named by @p path, normalized, and its id; none when @p path is empty.
std::pair<std::string, AssetId> fileNamed(std::string path) {
    if (path.empty()) {
        return {};
    }
    path = std::filesystem::path{path}.lexically_normal().generic_string();
    const AssetId id = AssetId::fromPath(std::filesystem::path{path});
    return {std::move(path), id};
}

/// @brief Reads the `motion` lines of the blend state @p state, from @p section.
void readMotions(const Section& section, const AnimGraph& graph, GraphState& state, bool twoAxes) {
    for (const Entry& entry : section.entries) {
        if (entry.name.text != "motion") {
            fail(graph.path, entry.name,
                 std::format("unknown entry '{}' of a state, expected 'motion'", entry.name.text));
        }
        const Fields fields{entry.fields, graph.path, "a motion", {"clip", "animations", "x", "y"}};
        GraphMotion motion{.clip = fields.requiredString("clip", entry.name, "a motion")};
        motion.clipId = clipId(motion.clip);
        std::tie(motion.animationsPath, motion.animations) = fileNamed(fields.string("animations").value_or(""));
        const std::optional<float> x = fields.number("x");
        if (!x) {
            fail(graph.path, entry.name, "a motion needs an x: where it plays alone");
        }
        motion.x = *x;
        const std::optional<float> y = fields.number("y");
        if (twoAxes != y.has_value()) {
            fail(graph.path, entry.name,
                 twoAxes ? "a motion of a state with 'x' and 'y' needs a y"
                         : "a motion of a state with only 'x' takes no y: give the state a 'y' parameter");
        }
        motion.y = y.value_or(0.0F);
        for (const GraphMotion& other : state.motions) {
            if (other.x == motion.x && other.y == motion.y) {
                fail(graph.path, entry.name, "two motions of a state are at the same place");
            }
        }
        state.motions.push_back(std::move(motion));
    }
    if (state.motions.empty()) {
        fail(graph.path, section.name, std::format("the blend state '{}' needs 'motion' lines, its clips", state.name));
    }
}

/// @return Where the editor draws what @p fields are of: their `editorX` and `editorY`, one alone counting the other as
/// 0; none without them.
std::optional<glm::vec2> placeFrom(const Fields& fields) {
    const std::optional<float> left = fields.number("editorX");
    const std::optional<float> top = fields.number("editorY");
    return left || top ? std::optional{glm::vec2{left.value_or(0.0F), top.value_or(0.0F)}} : std::nullopt;
}

/// @brief Reads a `[state]` section into @p graph; the parameters of a blend are resolved later (resolveBlend()).
void readState(const Section& section, AnimGraph& graph) {
    const Fields fields{section.attributes,
                        graph.path,
                        "a state",
                        {"name", "clip", "animations", "speed", "loop", "x", "y", "rootMotion", "editorX", "editorY"}};
    GraphState state{.name = fields.requiredString("name", section.name, "a state")};
    state.rootMotion = fields.boolean("rootMotion").value_or(false);
    if (state.rootMotion && graph.layers.size() > 1) {
        fail(graph.path, *fields.find("rootMotion"), "only a state of the base layer moves the entity (rootMotion)");
    }
    if (graph.findState(state.name)) {
        fail(graph.path, section.name, std::format("a state '{}' is already declared", state.name));
    }
    state.id = AssetId::fromPath(std::filesystem::path{state.name});
    state.speed = fields.number("speed").value_or(1.0F);
    state.loop = fields.boolean("loop").value_or(true);
    state.place = placeFrom(fields);
    const bool blend = fields.find("x") != nullptr;
    if (!blend) {
        if (const Token* y = fields.find("y")) {
            fail(graph.path, *y, "a state with a 'y' parameter needs an 'x' one too");
        }
        if (!section.entries.empty()) {
            fail(graph.path, section.entries.front().name,
                 "only a blend state (with an 'x' parameter) has 'motion' lines");
        }
        state.clip = fields.string("clip").value_or("");
        state.clipId = state.clip.empty() ? AssetId{} : clipId(state.clip);
        std::tie(state.animationsPath, state.animations) = fileNamed(fields.string("animations").value_or(""));
    } else {
        for (const std::string_view single : {"clip", "animations"}) {
            if (const Token* given = fields.find(single)) {
                fail(graph.path, *given,
                     std::format("a blend state takes its clips from its 'motion' lines, not '{}'", single));
            }
        }
        readMotions(section, graph, state, fields.find("y") != nullptr);
    }
    state.layer = graph.layers.size() - 1;
    graph.layers.back().states.push_back(graph.states.size());
    graph.states.push_back(std::move(state));
}

/// @brief Fails unless the last layer of @p graph has a state; @p where is the section after it.
void expectStates(const AnimGraph& graph, const Token& where) {
    const GraphLayer& last = graph.layers.back();
    if (!last.states.empty()) {
        return;
    }
    if (graph.layers.size() == 1) {
        fail(graph.path, where, "the base layer needs a [state] before the first [layer]");
    }
    fail(graph.path, where, std::format("the layer '{}' needs a [state] before the next [layer]", last.name));
}

/// @return The mode named by @p token.
LayerMode modeOf(const Token& token, std::string_view path) {
    if (token.kind == TokenKind::kName && token.text == "override") {
        return LayerMode::kOverride;
    }
    if (token.kind == TokenKind::kName && token.text == "additive") {
        return LayerMode::kAdditive;
    }
    fail(path, token, "'mode' must be override or additive");
}

/// @brief Reads the `mask` lines of a layer, from @p section, into @p layer.
void readMask(const Section& section, const AnimGraph& graph, GraphLayer& layer) {
    for (const Entry& entry : section.entries) {
        if (entry.name.text != "mask") {
            fail(graph.path, entry.name,
                 std::format("unknown entry '{}' of a layer, expected 'mask'", entry.name.text));
        }
        const Fields fields{entry.fields, graph.path, "a mask", {"subtree", "bone"}};
        const std::optional<std::string> subtree = fields.string("subtree");
        const std::optional<std::string> bone = fields.string("bone");
        if (subtree.has_value() == bone.has_value() || subtree.value_or(bone.value_or("")).empty()) {
            fail(graph.path, entry.name, "a mask takes one 'subtree' or one 'bone', a bone's name");
        }
        if (subtree) {
            layer.subtrees.push_back(*subtree);
        } else {
            layer.bones.push_back(*bone);
        }
    }
}

/// @return The side named by the field `side` of @p fields; both when it has none.
MarkerSide sideOf(const Fields& fields, std::string_view path) {
    const std::optional<std::string> side = fields.string("side");
    if (!side || *side == "both") {
        return MarkerSide::kBoth;
    }
    if (*side == "server") {
        return MarkerSide::kServer;
    }
    if (*side == "client") {
        return MarkerSide::kClient;
    }
    fail(path, *fields.find("side"), R"('side' is "server", "client" or "both")");
}

/// @return A part of a clip named @p name in @p fields, from 0 to 1; fails at @p where when it is missing.
float partOf(const Fields& fields, std::string_view name, const Token& where, std::string_view path) {
    const std::optional<float> part = fields.number(name);
    if (!part) {
        fail(path, where, std::format("'{}' needs '{}', a part of the clip from 0 to 1", where.text, name));
    }
    if (*part < 0.0F || *part > 1.0F) {
        fail(path, *fields.find(name), std::format("'{}' is a part of the clip, from 0 to 1", name));
    }
    return *part;
}

/// @brief Reads a `[clip]` section, the markers of a clip, into @p graph.
void readClip(const Section& section, AnimGraph& graph) {
    const Fields fields{section.attributes, graph.path, "a clip", {"name", "animations"}};
    GraphClip clip{.clip = fields.requiredString("name", section.name, "a clip")};
    clip.clipId = clipId(clip.clip);
    std::tie(clip.animationsPath, clip.animations) = fileNamed(fields.string("animations").value_or(""));
    if (std::ranges::any_of(graph.clips, [&clip](const GraphClip& other) {
            return other.clipId == clip.clipId && other.animations == clip.animations;
        })) {
        fail(graph.path, section.name, std::format("the clip '{}' already has a [clip] section", clip.clip));
    }
    for (const Entry& entry : section.entries) {
        const bool interval = entry.name.text == "interval";
        if (!interval && entry.name.text != "marker") {
            fail(graph.path, entry.name,
                 std::format("unknown entry '{}' of a clip, expected 'marker' or 'interval'", entry.name.text));
        }
        const Fields marker{entry.fields, graph.path, interval ? "an interval" : "a marker",
                            interval ? std::initializer_list<std::string_view>{"name", "from", "to", "side"}
                                     : std::initializer_list<std::string_view>{"name", "at", "side"}};
        GraphMarker read{.name = marker.requiredString("name", entry.name, interval ? "an interval" : "a marker")};
        read.side = sideOf(marker, graph.path);
        if (interval) {
            read.from = partOf(marker, "from", entry.name, graph.path);
            read.to = partOf(marker, "to", entry.name, graph.path);
            if (*read.to <= read.from) {
                fail(graph.path, *marker.find("to"), "an interval ends after it begins: 'to' is above 'from'");
            }
        } else {
            read.from = partOf(marker, "at", entry.name, graph.path);
        }
        clip.markers.push_back(std::move(read));
    }
    graph.clips.push_back(std::move(clip));
}

/// @return The joint named by the field `joint` of @p fields; a cone when it has none.
RagdollJoint jointOf(const Fields& fields, std::string_view path) {
    const std::optional<std::string> joint = fields.string("joint");
    if (!joint || *joint == "cone") {
        return RagdollJoint::kCone;
    }
    if (*joint == "hinge") {
        return RagdollJoint::kHinge;
    }
    if (*joint == "fixed") {
        return RagdollJoint::kFixed;
    }
    fail(path, *fields.find("joint"), R"('joint' is "cone", "hinge" or "fixed")");
}

/// @brief Fails when @p fields has one of @p names, which only a @p joint reads.
void refuseFields(const Fields& fields, std::initializer_list<std::string_view> names, std::string_view joint,
                  std::string_view path) {
    for (const std::string_view name : names) {
        if (const Token* given = fields.find(name)) {
            fail(path, *given, std::format("'{}' is for a body whose joint is \"{}\"", name, joint));
        }
    }
}

/// @return The number named @p name in @p fields, or @p fallback; fails out of @p least to @p most.
float numberBetween(const Fields& fields, std::string_view name, float fallback, float least, float most,
                    std::string_view path) {
    const float number = fields.number(name).value_or(fallback);
    if (number < least || number > most) {
        fail(path, *fields.find(name), std::format("'{}' is an angle in degrees, from {} to {}", name, least, most));
    }
    return number;
}

/// @return The number named @p name in @p fields, or @p fallback; fails when it is not above 0.
float numberAboveZero(const Fields& fields, std::string_view name, float fallback, std::string_view path) {
    const float number = fields.number(name).value_or(fallback);
    if (number <= 0.0F) {
        fail(path, *fields.find(name), std::format("'{}' is above 0", name));
    }
    return number;
}

/// @brief Reads the axis and the limits of a hinge from the fields of its body.
void readHinge(const Fields& fields, const Token& where, GraphRagdollBody& body, std::string_view path) {
    constexpr float kHalfTurn = 180.0F;
    if (fields.find("min") == nullptr || fields.find("max") == nullptr) {
        fail(path, where, "a hinge needs 'min' and 'max', its limits in degrees");
    }
    body.min = numberBetween(fields, "min", body.min, -kHalfTurn, 0.0F, path);
    body.max = numberBetween(fields, "max", body.max, 0.0F, kHalfTurn, path);
    if (fields.find("axisX") == nullptr && fields.find("axisY") == nullptr && fields.find("axisZ") == nullptr) {
        return;
    }
    body.axis = {fields.number("axisX").value_or(0.0F), fields.number("axisY").value_or(0.0F),
                 fields.number("axisZ").value_or(0.0F)};
    if (body.axis == glm::vec3{0.0F}) {
        fail(path, where, "the axis of a hinge has a length: give 'axisX', 'axisY' or 'axisZ'");
    }
}

/// @brief Reads the `[ragdoll]` section into @p graph: its bodies.
void readRagdoll(const Section& section, AnimGraph& graph) {
    constexpr float kHalfTurn = 180.0F;
    const Fields none{section.attributes, graph.path, "the ragdoll section", {}};
    if (!graph.ragdoll.empty()) {
        fail(graph.path, section.name, "a graph has one [ragdoll] section");
    }
    for (const Entry& entry : section.entries) {
        if (entry.name.text != "body") {
            fail(graph.path, entry.name,
                 std::format("unknown entry '{}' of a ragdoll, expected 'body'", entry.name.text));
        }
        const Fields fields{
            entry.fields,
            graph.path,
            "a body",
            {"bone", "tip", "radius", "mass", "joint", "swing", "twist", "axisX", "axisY", "axisZ", "min", "max"}};
        GraphRagdollBody body{.bone = fields.requiredString("bone", entry.name, "a body")};
        body.boneId = boneId(body.bone);
        if (std::ranges::contains(graph.ragdoll, body.boneId, &GraphRagdollBody::boneId)) {
            fail(graph.path, *fields.find("bone"), std::format("the bone '{}' already has a body", body.bone));
        }
        body.tip = fields.string("tip").value_or("");
        body.radius = numberAboveZero(fields, "radius", body.radius, graph.path);
        body.mass = numberAboveZero(fields, "mass", body.mass, graph.path);
        body.joint = jointOf(fields, graph.path);
        if (body.joint != RagdollJoint::kCone) {
            refuseFields(fields, {"swing", "twist"}, "cone", graph.path);
        }
        if (body.joint == RagdollJoint::kHinge) {
            readHinge(fields, entry.name, body, graph.path);
        } else {
            refuseFields(fields, {"axisX", "axisY", "axisZ", "min", "max"}, "hinge", graph.path);
        }
        body.swing = numberBetween(fields, "swing", body.swing, 0.0F, kHalfTurn, graph.path);
        body.twist = numberBetween(fields, "twist", body.twist, 0.0F, kHalfTurn, graph.path);
        graph.ragdoll.push_back(std::move(body));
    }
    if (graph.ragdoll.empty()) {
        fail(graph.path, section.name, "a ragdoll needs a body, as body = { bone=\"hips\" }");
    }
}

/// @brief Reads a `[layer]` section into @p graph: the states after it are its own.
void readLayer(const Section& section, AnimGraph& graph) {
    expectStates(graph, section.name);
    const Fields fields{section.attributes, graph.path, "a layer", {"name", "mode", "weight", "editorX", "editorY"}};
    GraphLayer layer{.name = fields.requiredString("name", section.name, "a layer")};
    if (graph.findLayer(layer.name)) {
        fail(graph.path, section.name, std::format("a layer '{}' is already declared", layer.name));
    }
    layer.id = AssetId::fromPath(std::filesystem::path{layer.name});
    if (const Token* mode = fields.find("mode")) {
        layer.mode = modeOf(*mode, graph.path);
    }
    layer.weight = fields.number("weight").value_or(1.0F);
    if (layer.weight < 0.0F || layer.weight > 1.0F) {
        fail(graph.path, *fields.find("weight"), "'weight' is from 0 to 1");
    }
    layer.anyPlace = placeFrom(fields);
    readMask(section, graph, layer);
    graph.layers.push_back(std::move(layer));
}

/// @return The index of the number parameter named by the attribute @p axis of @p fields.
std::size_t axisParameter(const Fields& fields, std::string_view axis, const AnimGraph& graph) {
    const std::string name = fields.string(axis).value_or("");
    const Token& where = *fields.find(axis);
    const std::optional<std::size_t> parameter = graph.findParameter(name);
    if (!parameter) {
        fail(graph.path, where, std::format("unknown parameter '{}'", name));
    }
    const ParameterType type = graph.parameters.at(*parameter).type;
    if (type != ParameterType::kFloat && type != ParameterType::kInt) {
        fail(graph.path, where, std::format("a blend follows a float or int parameter, and '{}' is not one", name));
    }
    return *parameter;
}

/// @brief Resolves the parameters of the blend state @p state, read from @p section, once every parameter is read,
/// and triangulates a 2D blend.
void resolveBlend(const Section& section, const AnimGraph& graph, GraphState& state) {
    const Fields fields{section.attributes,
                        graph.path,
                        "a state",
                        {"name", "clip", "animations", "speed", "loop", "x", "y", "rootMotion", "editorX", "editorY"}};
    if (fields.find("x") == nullptr) {
        return;
    }
    state.x = axisParameter(fields, "x", graph);
    if (fields.find("y") == nullptr) {
        return;
    }
    state.y = axisParameter(fields, "y", graph);
    std::vector<glm::vec2> points;
    points.reserve(state.motions.size());
    for (const GraphMotion& motion : state.motions) {
        points.emplace_back(motion.x, motion.y);
    }
    state.triangulation = triangulate(points);
}

/// @return The index of the state named by the attribute @p name of @p fields.
std::size_t stateNamed(const Fields& fields, std::string_view name, const Section& section, const AnimGraph& graph) {
    const std::string state = fields.requiredString(name, section.name, "a transition");
    const std::optional<std::size_t> found = graph.findState(state);
    if (!found) {
        fail(graph.path, *fields.find(name), std::format("unknown state '{}'", state));
    }
    return *found;
}

/// @return The condition of a `when` entry.
GraphCondition conditionOf(const Entry& entry, const AnimGraph& graph) {
    const Fields fields{entry.fields,
                        graph.path,
                        "a condition",
                        {"parameter", "above", "below", "atLeast", "atMost", "equals", "differs"}};
    const std::string name = fields.requiredString("parameter", entry.name, "a condition");
    const std::optional<std::size_t> parameter = graph.findParameter(name);
    if (!parameter) {
        fail(graph.path, *fields.find("parameter"), std::format("unknown parameter '{}'", name));
    }
    const ParameterType type = graph.parameters.at(*parameter).type;
    GraphCondition condition{.parameter = *parameter, .comparison = Comparison::kSet, .value = 0.0F};
    static constexpr auto kComparisons =
        std::to_array<std::pair<std::string_view, Comparison>>({{"above", Comparison::kAbove},
                                                                {"below", Comparison::kBelow},
                                                                {"atLeast", Comparison::kAtLeast},
                                                                {"atMost", Comparison::kAtMost},
                                                                {"equals", Comparison::kEquals},
                                                                {"differs", Comparison::kDiffers}});
    int given = 0;
    for (const auto& [key, comparison] : kComparisons) {
        const Token* value = fields.find(key);
        if (value == nullptr) {
            continue;
        }
        ++given;
        condition.comparison = comparison;
        if (type == ParameterType::kBool) {
            if (comparison != Comparison::kEquals && comparison != Comparison::kDiffers) {
                fail(graph.path, *value, std::format("the bool '{}' is tested with equals or differs", name));
            }
            condition.value = fields.boolean(key).value_or(false) ? 1.0F : 0.0F;
        } else {
            condition.value = fields.numberOf(*value, key);
        }
    }
    if (type == ParameterType::kTrigger && given != 0) {
        fail(graph.path, entry.name, std::format("the trigger '{}' takes no comparison: it is set or not", name));
    }
    if (type != ParameterType::kTrigger && given != 1) {
        fail(graph.path, entry.name,
             std::format("a condition on '{}' takes one of 'above', 'below', 'atLeast', 'atMost', 'equals', 'differs'",
                         name));
    }
    return condition;
}

/// @brief Reads a `[transition]` section into @p graph, whose states and parameters are all read.
void readTransition(const Section& section, AnimGraph& graph) {
    const Fields fields{section.attributes, graph.path, "a transition", {"from", "to", "fade", "exit"}};
    GraphTransition transition{.line = section.name.line};
    if (fields.string("from") != std::optional<std::string>{"*"}) {
        transition.from = stateNamed(fields, "from", section, graph);
    }
    transition.to = stateNamed(fields, "to", section, graph);
    if (transition.from && graph.states.at(*transition.from).layer != graph.states.at(transition.to).layer) {
        fail(graph.path, *fields.find("from"), "a transition goes between two states of the same layer");
    }
    transition.fade = fields.number("fade").value_or(graph.fade);
    transition.exit = fields.number("exit");
    if (transition.fade < 0.0F) {
        fail(graph.path, *fields.find("fade"), "'fade' is 0 or more");
    }
    if (transition.exit && (*transition.exit < 0.0F || *transition.exit > 1.0F)) {
        fail(graph.path, *fields.find("exit"), "'exit' is a part of the clip, from 0 to 1");
    }
    for (const Entry& entry : section.entries) {
        if (entry.name.text != "when") {
            fail(graph.path, entry.name,
                 std::format("unknown entry '{}' of a transition, expected 'when'", entry.name.text));
        }
        transition.conditions.push_back(conditionOf(entry, graph));
    }
    if (transition.conditions.empty() && !transition.exit) {
        fail(graph.path, section.name, "a transition needs a 'when' or an 'exit', or it would pass at once");
    }
    graph.transitions.push_back(std::move(transition));
}

/// @brief Reads the `[animgraph]` section into @p graph.
void readHeader(const Section& section, AnimGraph& graph) {
    const Fields fields{
        section.attributes, graph.path, "the animgraph section", {"format", "fade", "root", "editorX", "editorY"}};
    graph.root = fields.string("root").value_or("");
    graph.layers.front().anyPlace = placeFrom(fields);  // the base layer has no section of its own
    if (const std::optional<float> format = fields.number("format"); format && *format != 1.0F) {
        fail(graph.path, *fields.find("format"), "this engine reads format 1");
    }
    graph.fade = fields.number("fade").value_or(graph.fade);
    if (graph.fade < 0.0F) {
        fail(graph.path, *fields.find("fade"), "'fade' is 0 or more");
    }
}

/// @brief Fails unless @p section, which takes no entries, has none.
void expectNoEntries(const Section& section, std::string_view path) {
    if (!section.entries.empty()) {
        fail(path, section.entries.front().name, std::format("a {} section takes no entries", section.name.text));
    }
}
/// @return @p text as a string of the format: in double quotes, its quotes, backslashes, new lines and tabs escaped.
std::string quotedString(std::string_view text) {
    std::string quoted{"\""};
    for (const char letter : text) {
        switch (letter) {
            case '"':
                quoted += "\\\"";
                break;
            case '\\':
                quoted += "\\\\";
                break;
            case '\n':
                quoted += "\\n";
                break;
            case '\t':
                quoted += "\\t";
                break;
            default:
                quoted += letter;
        }
    }
    return quoted + '"';
}

/// @return ` key="text"`, or nothing when @p text is empty.
std::string stringKey(std::string_view key, std::string_view text) {
    return text.empty() ? std::string{} : std::format(" {}={}", key, quotedString(text));
}

/// @return ` editorX=... editorY=...`, or nothing with no @p place.
std::string placeText(const std::optional<glm::vec2>& place) {
    return place ? std::format(" editorX={} editorY={}", place->x, place->y) : std::string{};
}

/// @return The name of the type @p type, as a `[parameter]` writes it.
std::string_view typeName(ParameterType type) {
    switch (type) {
        case ParameterType::kInt:
            return "int";
        case ParameterType::kBool:
            return "bool";
        case ParameterType::kTrigger:
            return "trigger";
        case ParameterType::kFloat:
            break;
    }
    return "float";
}

/// @return @p value as a bool of the format.
std::string_view boolText(float value) { return value != 0.0F ? "true" : "false"; }

/// @brief Writes the `[parameter]` sections of @p graph.
void writeParameters(const AnimGraph& graph, std::string& text) {
    for (const GraphParameter& parameter : graph.parameters) {
        text += std::format("[parameter name={} type={}", quotedString(parameter.name), typeName(parameter.type));
        if (parameter.type == ParameterType::kBool && parameter.defaultValue != 0.0F) {
            text += " default=true";
        } else if (parameter.type != ParameterType::kBool && parameter.type != ParameterType::kTrigger &&
                   parameter.defaultValue != 0.0F) {
            text += std::format(" default={}", parameter.defaultValue);
        }
        text += "]\n";
    }
}

/// @brief Writes the `[state]` section of @p state and its motions.
void writeState(const AnimGraph& graph, const GraphState& state, std::string& text) {
    text += std::format("[state name={}", quotedString(state.name));
    if (state.x) {
        text += stringKey("x", graph.parameters.at(*state.x).name);
        if (state.y) {
            text += stringKey("y", graph.parameters.at(*state.y).name);
        }
    } else {
        text += stringKey("clip", state.clip) + stringKey("animations", state.animationsPath);
    }
    if (state.speed != 1.0F) {
        text += std::format(" speed={}", state.speed);
    }
    if (!state.loop) {
        text += " loop=false";
    }
    if (state.rootMotion) {
        text += " rootMotion=true";
    }
    text += placeText(state.place);
    text += "]\n";
    if (!state.isBlend()) {
        return;
    }
    for (const GraphMotion& motion : state.motions) {
        text += std::format("motion = {{ clip={}, x={}", quotedString(motion.clip), motion.x);
        if (state.y) {
            text += std::format(", y={}", motion.y);
        }
        if (!motion.animationsPath.empty()) {
            text += std::format(", animations={}", quotedString(motion.animationsPath));
        }
        text += " }\n";
    }
}

/// @brief Writes the layers of @p graph, each with its states.
void writeLayers(const AnimGraph& graph, std::string& text) {
    for (std::size_t index = 0; index < graph.layers.size(); ++index) {
        const GraphLayer& layer = graph.layers.at(index);
        if (index != 0) {
            text += std::format("\n[layer name={}", quotedString(layer.name));
            if (layer.mode == LayerMode::kAdditive) {
                text += " mode=additive";
            }
            if (layer.weight != 1.0F) {
                text += std::format(" weight={}", layer.weight);
            }
            text += placeText(layer.anyPlace);
            text += "]\n";
            for (const std::string& subtree : layer.subtrees) {
                text += std::format("mask = {{ subtree={} }}\n", quotedString(subtree));
            }
            for (const std::string& bone : layer.bones) {
                text += std::format("mask = {{ bone={} }}\n", quotedString(bone));
            }
        }
        for (const std::size_t state : layer.states) {
            writeState(graph, graph.states.at(state), text);
        }
    }
}

/// @return The `when` entry of @p condition.
std::string conditionText(const AnimGraph& graph, const GraphCondition& condition) {
    const GraphParameter& parameter = graph.parameters.at(condition.parameter);
    std::string text = std::format("when = {{ parameter={}", quotedString(parameter.name));
    std::string_view key;
    switch (condition.comparison) {
        case Comparison::kAbove:
            key = "above";
            break;
        case Comparison::kBelow:
            key = "below";
            break;
        case Comparison::kAtLeast:
            key = "atLeast";
            break;
        case Comparison::kAtMost:
            key = "atMost";
            break;
        case Comparison::kEquals:
            key = "equals";
            break;
        case Comparison::kDiffers:
            key = "differs";
            break;
        case Comparison::kSet:
            break;
    }
    if (!key.empty() && parameter.type == ParameterType::kBool) {
        text += std::format(", {}={}", key, boolText(condition.value));
    } else if (!key.empty()) {
        text += std::format(", {}={}", key, condition.value);
    }
    return text + " }\n";
}

/// @brief Writes the `[transition]` sections of @p graph.
void writeTransitions(const AnimGraph& graph, std::string& text) {
    for (const GraphTransition& transition : graph.transitions) {
        const std::string from = transition.from ? graph.states.at(*transition.from).name : std::string{"*"};
        text += std::format("\n[transition from={} to={}", quotedString(from),
                            quotedString(graph.states.at(transition.to).name));
        if (transition.fade != graph.fade) {
            text += std::format(" fade={}", transition.fade);
        }
        if (transition.exit) {
            text += std::format(" exit={}", *transition.exit);
        }
        text += "]\n";
        for (const GraphCondition& condition : transition.conditions) {
            text += conditionText(graph, condition);
        }
    }
}

/// @return ` side="..."`, or nothing for both sides.
std::string_view sideText(MarkerSide side) {
    switch (side) {
        case MarkerSide::kServer:
            return R"(, side="server")";
        case MarkerSide::kClient:
            return R"(, side="client")";
        case MarkerSide::kBoth:
            break;
    }
    return "";
}

/// @brief Writes the `[clip]` sections of @p graph.
void writeClips(const AnimGraph& graph, std::string& text) {
    for (const GraphClip& clip : graph.clips) {
        text +=
            std::format("\n[clip name={}{}]\n", quotedString(clip.clip), stringKey("animations", clip.animationsPath));
        for (const GraphMarker& marker : clip.markers) {
            if (marker.to) {
                text += std::format("interval = {{ name={}, from={}, to={}{} }}\n", quotedString(marker.name),
                                    marker.from, *marker.to, sideText(marker.side));
            } else {
                text += std::format("marker = {{ name={}, at={}{} }}\n", quotedString(marker.name), marker.from,
                                    sideText(marker.side));
            }
        }
    }
}

/// @return `, key=value`, or nothing when @p value is the default one.
std::string numberField(std::string_view key, float value, float byDefault) {
    return value == byDefault ? std::string{} : std::format(", {}={}", key, value);
}

/// @brief Writes the `[ragdoll]` section of @p graph, when it has one.
void writeRagdoll(const AnimGraph& graph, std::string& text) {
    if (graph.ragdoll.empty()) {
        return;
    }
    const GraphRagdollBody byDefault;
    text += "\n[ragdoll]\n";
    for (const GraphRagdollBody& body : graph.ragdoll) {
        text += std::format("body = {{ bone={}", quotedString(body.bone));
        text += body.tip.empty() ? std::string{} : std::format(", tip={}", quotedString(body.tip));
        text += numberField("radius", body.radius, byDefault.radius);
        text += numberField("mass", body.mass, byDefault.mass);
        switch (body.joint) {
            case RagdollJoint::kCone:
                text += numberField("swing", body.swing, byDefault.swing);
                text += numberField("twist", body.twist, byDefault.twist);
                break;
            case RagdollJoint::kHinge:
                text += R"(, joint="hinge")";
                if (body.axis != byDefault.axis) {
                    text += std::format(", axisX={}, axisY={}, axisZ={}", body.axis.x, body.axis.y, body.axis.z);
                }
                text += std::format(", min={}, max={}", body.min, body.max);
                break;
            case RagdollJoint::kFixed:
                text += R"(, joint="fixed")";
                break;
        }
        text += " }\n";
    }
}
}  // namespace

std::optional<std::size_t> AnimGraph::findState(core::asset::AssetId id) const {
    const auto found = std::ranges::find(states, id, &GraphState::id);
    return found != states.end() ? std::optional{static_cast<std::size_t>(found - states.begin())} : std::nullopt;
}

std::optional<std::size_t> AnimGraph::findState(std::string_view name) const {
    const auto found = std::ranges::find(states, name, &GraphState::name);
    return found != states.end() ? std::optional{static_cast<std::size_t>(found - states.begin())} : std::nullopt;
}

const GraphClip* AnimGraph::findClip(core::asset::AssetId file, core::asset::AssetId clip) const {
    const GraphClip* any = nullptr;
    for (const GraphClip& read : clips) {
        if (read.clipId != clip) {
            continue;
        }
        if (read.animations == file) {
            return &read;
        }
        if (read.animations == core::asset::AssetId{}) {
            any = &read;
        }
    }
    return any;
}

std::optional<std::size_t> AnimGraph::findLayer(std::string_view name) const {
    const auto found = std::ranges::find(layers, name, &GraphLayer::name);
    return found != layers.end() ? std::optional{static_cast<std::size_t>(found - layers.begin())} : std::nullopt;
}

std::optional<std::size_t> AnimGraph::findParameter(std::string_view name) const {
    const auto found = std::ranges::find(parameters, name, &GraphParameter::name);
    return found != parameters.end() ? std::optional{static_cast<std::size_t>(found - parameters.begin())}
                                     : std::nullopt;
}

AnimGraph readAnimGraph(std::string_view text, std::string_view path) {
    AnimGraph graph{.path = std::string{path}};
    graph.layers.push_back(
        GraphLayer{.name = std::string{kBaseLayer}, .id = AssetId::fromPath(std::filesystem::path{kBaseLayer})});
    const std::vector<Section> sections = Parser{Lexer{text, path}.tokens(), path}.sections();
    // Two passes: a transition may come before the states and parameters it names.
    for (std::size_t index = 0; index < sections.size(); ++index) {
        const Section& section = sections.at(index);
        const std::string& kind = section.name.text;
        if (kind == "animgraph") {
            if (index != 0) {
                fail(path, section.name, "the [animgraph] section comes first");
            }
            expectNoEntries(section, path);
            readHeader(section, graph);
        } else if (kind == "parameter") {
            expectNoEntries(section, path);
            readParameter(section, graph);
        } else if (kind == "state") {
            readState(section, graph);
        } else if (kind == "layer") {
            readLayer(section, graph);
        } else if (kind == "clip") {
            readClip(section, graph);
        } else if (kind == "ragdoll") {
            readRagdoll(section, graph);
        } else if (kind != "transition") {
            fail(path, section.name,
                 std::format("unknown section '{}', expected animgraph, parameter, state, layer, transition, clip or "
                             "ragdoll",
                             kind));
        }
    }
    if (graph.states.empty()) {
        throw exceptions::AnimGraphException{std::format("{}: an animation graph needs a [state]", path)};
    }
    if (graph.layers.back().states.empty()) {
        throw exceptions::AnimGraphException{
            std::format("{}: the layer '{}' needs a [state]", path, graph.layers.back().name)};
    }
    std::size_t state = 0;
    for (const Section& section : sections) {
        if (section.name.text == "state") {
            resolveBlend(section, graph, graph.states.at(state++));
        } else if (section.name.text == "transition") {
            readTransition(section, graph);
        }
    }
    return graph;
}

std::string writeAnimGraph(const AnimGraph& graph) {
    std::string text = std::format("[animgraph format=1 fade={}{}{}]\n", graph.fade, stringKey("root", graph.root),
                                   graph.layers.empty() ? std::string{} : placeText(graph.layers.front().anyPlace));
    if (!graph.parameters.empty()) {
        text += '\n';
        writeParameters(graph, text);
    }
    text += '\n';
    writeLayers(graph, text);
    writeTransitions(graph, text);
    writeClips(graph, text);
    writeRagdoll(graph, text);
    return text;
}

}  // namespace aylo::plugins::animation
