/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** CapsuleTextTests
*/

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Disabled.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/type/String.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep
#include "plugins/GlmReflection.hpp"      // IWYU pragma: keep
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/NodeReference.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/capsule/format/CapsuleText.hpp"
#include "plugins/ui/UiNode.hpp"

namespace aylo::test::capsule_text {
struct Health {
    std::int32_t value{1};
};
AYLO_ECS_COMPONENT(Health, "test.text.Health", value);

struct Pose {
    glm::vec2 position{0.F};
    float rotation{0.F};
};
AYLO_ECS_COMPONENT(Pose, "test.text.Pose", position, rotation);

struct Sprite {
    core::asset::AssetId texture;
    std::int16_t layer{0};
    bool flip{false};
};
AYLO_ECS_COMPONENT(Sprite, "test.text.Sprite", texture, layer, flip);

struct Label {
    std::string text;
    std::vector<std::int32_t> points;
    std::array<float, 2> pair{};
    ecs::String tag;
};
AYLO_ECS_COMPONENT(Label, "test.text.Label", text, points, pair, tag);

struct Wide {
    double big{0.0};
    std::uint8_t small{0};
    std::int64_t negative{0};
};
AYLO_ECS_COMPONENT(Wide, "test.text.Wide", big, small, negative);

struct Target {
    ecs::Entity entity;
};
AYLO_ECS_COMPONENT(Target, "test.text.Target", entity);

struct Route {
    std::vector<ecs::Entity> stops;
};
AYLO_ECS_COMPONENT(Route, "test.text.Route", stops);

struct Enemy {};
AYLO_ECS_COMPONENT(Enemy, "test.text.Enemy");
}  // namespace aylo::test::capsule_text

namespace capsule = aylo::plugins::capsule;
namespace format = aylo::plugins::capsule::format;
namespace tt = aylo::test::capsule_text;

namespace {
/// @brief A world with the test components registered, and capsules to read into.
class CapsuleTextTest : public ::testing::Test {
  protected:
    void SetUp() override {
        aylo::ecs::Components& components = world.getComponents();
        static_cast<void>(components.registerType<tt::Health>());
        static_cast<void>(components.registerType<tt::Pose>());
        static_cast<void>(components.registerType<tt::Sprite>());
        static_cast<void>(components.registerType<tt::Label>());
        static_cast<void>(components.registerType<tt::Wide>());
        static_cast<void>(components.registerType<tt::Target>());
        static_cast<void>(components.registerType<tt::Route>());
        static_cast<void>(components.registerType<tt::Enemy>());
    }

    /// @return The capsule `text` describes, at `path`.
    capsule::Capsule read(std::string_view text, std::string_view path = "actors/test.actor") {
        return format::readCapsule(path, text, world.getComponents(), capsules);
    }

    /// @return The message reading `text` fails with, or an empty string if it does not fail.
    std::string errorOf(std::string_view text) {
        try {
            static_cast<void>(read(text));
        } catch (const capsule::exceptions::CapsuleException& error) {
            return error.what();
        }
        return "";
    }

    /// @return A node's value of `T`, or nullptr.
    template <typename T>
    const T* get(const capsule::Capsule& read, std::size_t node) const {
        return read.getNodes()[node].values.get<T>(world.getComponents());
    }

    aylo::ecs::World world;      ///< Holds the components.
    capsule::Capsules capsules;  ///< Instanced capsules and asset paths.
};
}  // namespace

TEST_F(CapsuleTextTest, ReadsTheNodesAndTheirValues) {
    const capsule::Capsule boss = read(R"(
        [capsule format=1]
        # a boss with a turret
        [node path="."]
        test.text.Health = { value = 50 }
        test.text.Enemy = {}

        [node path="Turret" instance="actors/./turret.actor" side=both]
        test.text.Pose = { position = (-40, 0.5), rotation = 1.25 }

        [node path="Turret/Muzzle" side=client]
        test.text.Label = { text = "fire \"now\"", points = [1, -2, 3], pair = [0.5, 2], tag = "muzzle" }
    )");
    EXPECT_EQ(boss.getPath(), "actors/test.actor");
    const auto nodes = boss.getNodes();
    ASSERT_EQ(nodes.size(), 3U);
    EXPECT_EQ(get<tt::Health>(boss, 0)->value, 50);
    EXPECT_TRUE(nodes[0].values.has(*world.getComponents().find("test.text.Enemy")));
    EXPECT_EQ(nodes[1].name, "Turret");
    ASSERT_TRUE(nodes[1].instance);
    EXPECT_EQ(nodes[1].instance->path, "actors/turret.actor");  // normalized
    EXPECT_EQ(nodes[1].side, aylo::ecs::Side::kBoth);
    EXPECT_FLOAT_EQ(get<tt::Pose>(boss, 1)->position.x, -40.F);
    EXPECT_FLOAT_EQ(get<tt::Pose>(boss, 1)->position.y, 0.5F);
    EXPECT_FLOAT_EQ(get<tt::Pose>(boss, 1)->rotation, 1.25F);
    EXPECT_EQ(nodes[2].parent, 1U);
    EXPECT_EQ(nodes[2].side, aylo::ecs::Side::kClient);
    const tt::Label* label = get<tt::Label>(boss, 2);
    ASSERT_NE(label, nullptr);
    EXPECT_EQ(label->text, "fire \"now\"");
    EXPECT_EQ(label->points, (std::vector<std::int32_t>{1, -2, 3}));
    EXPECT_FLOAT_EQ(label->pair[1], 2.F);
    EXPECT_EQ(label->tag.view(), "muzzle");
}

TEST_F(CapsuleTextTest, StartsAComponentFromItsDefaults) {
    const capsule::Capsule read = this->read(R"([node path="."]
test.text.Health = {}
test.text.Wide = { big = 1e300, small = 255, negative = -9000000000 })");
    EXPECT_EQ(get<tt::Health>(read, 0)->value, 1);  // the C++ default
    EXPECT_DOUBLE_EQ(get<tt::Wide>(read, 0)->big, 1e300);
    EXPECT_EQ(get<tt::Wide>(read, 0)->small, 255);
    EXPECT_EQ(get<tt::Wide>(read, 0)->negative, -9000000000);
}

TEST_F(CapsuleTextTest, MergesAnInstanceNodesFieldsOntoTheInstancedRoot) {
    capsules.define(read(R"([node path="."]
test.text.Pose = { position = (1, 2), rotation = 0.5 }
test.text.Health = { value = 5 })",
                         "actors/turret.actor"));
    std::vector<std::string> loaded;
    const capsule::Capsule boss =
        format::readCapsule("actors/boss.actor", R"([node path="."]
[node path="Turret" instance="actors/turret.actor"]
test.text.Pose = { rotation = 3 }
test.text.Wide = { small = 2 })",
                            world.getComponents(), capsules, [&](std::string_view path) { loaded.emplace_back(path); });
    EXPECT_EQ(loaded, (std::vector<std::string>{"actors/turret.actor"}));  // asked before it is looked up
    const tt::Pose* pose = get<tt::Pose>(boss, 1);
    EXPECT_FLOAT_EQ(pose->position.x, 1.F);  // the turret's
    EXPECT_FLOAT_EQ(pose->rotation, 3.F);    // the node's
    EXPECT_EQ(get<tt::Wide>(boss, 1)->small, 2);
    EXPECT_FALSE(boss.getNodes()[1].values.has(*world.getComponents().find("test.text.Health")));  // only what it sets
}

TEST_F(CapsuleTextTest, ReadsAssetPathsAndRemembersThem) {
    const capsule::Capsule read = this->read(R"([node path="."]
test.text.Sprite = { texture = "sprites/./ship.png", layer = -3, flip = true }
[node path="Raw"]
test.text.Sprite = { texture = 0x2a })");
    const tt::Sprite* sprite = get<tt::Sprite>(read, 0);
    EXPECT_EQ(sprite->texture, aylo::core::asset::AssetId::fromPath("sprites/ship.png"));
    EXPECT_EQ(sprite->layer, -3);
    EXPECT_TRUE(sprite->flip);
    ASSERT_NE(capsules.findAssetPath(sprite->texture), nullptr);
    EXPECT_EQ(*capsules.findAssetPath(sprite->texture), "sprites/ship.png");
    EXPECT_EQ(get<tt::Sprite>(read, 1)->texture.value, 42U);
}

TEST_F(CapsuleTextTest, ReadsAnEmptyFileAsARootOnly) {
    const capsule::Capsule read = this->read("# nothing yet\n");
    EXPECT_EQ(read.getNodes().size(), 1U);
}

TEST_F(CapsuleTextTest, WritesTheFieldsThatDifferFromWhereReadingStarts) {
    capsules.define(read(R"([node path="."]
test.text.Pose = { position = (1, 2) })",
                         "actors/turret.actor"));
    const capsule::Capsule boss = read(R"([node path="."]
test.text.Health = { value = 50 }
test.text.Enemy = {}
test.text.Sprite = { texture = "sprites/boss.png" }
[node path="Left" instance="actors/turret.actor" side=client]
test.text.Pose = { rotation = 0.1 }
[node path="Left/Tag"]
test.text.Label = { text = "a\nb", points = [4], tag = "x" })");
    EXPECT_EQ(format::writeCapsule(boss, world.getComponents(), capsules), R"([capsule format=1]

[node path="."]
test.text.Health = { value = 50 }
test.text.Enemy = {}
test.text.Sprite = { texture = "sprites/boss.png" }

[node path="Left" instance="actors/turret.actor" side=client]
test.text.Pose = { rotation = 0.1 }

[node path="Left/Tag"]
test.text.Label = { text = "a\nb", points = [4], tag = "x" }
)");
}

TEST_F(CapsuleTextTest, ReadsWhatItWritesBackTheSame) {
    const capsule::Capsule first = read(R"([node path="."]
test.text.Pose = { position = (-0.3, 1e-7), rotation = 3.14159 }
test.text.Wide = { big = 0.1, small = 7, negative = -1 }
test.text.Sprite = { texture = 0x123456789abcdef0, layer = 2 }
[node path="A" side=both]
test.text.Label = { text = "tab\there", pair = [1.5, -2.25] }
[node path="A/B"]
test.text.Health = { value = -7 })");
    const std::string written = format::writeCapsule(first, world.getComponents(), capsules);
    const capsule::Capsule second = read(written);
    EXPECT_EQ(format::writeCapsule(second, world.getComponents(), capsules), written);
    EXPECT_EQ(get<tt::Pose>(second, 0)->position.y, 1e-7F);  // floats read back exactly
    EXPECT_EQ(get<tt::Wide>(second, 0)->big, 0.1);
    EXPECT_EQ(get<tt::Sprite>(second, 0)->texture.value, 0x123456789abcdef0U);
}

TEST_F(CapsuleTextTest, ReadsAnEntityFieldAsTheNodeItNamesEvenAfterIt) {
    const capsule::Capsule door = read(R"([node path="."]
test.text.Target = { entity = "Frame/Switch" }
test.text.Route = { stops = ["Frame", ".", ""] }
[node path="Frame"]
test.text.Target = { entity = "" }
[node path="Frame/Switch"])");
    const capsule::CapsuleId id = door.getId();
    EXPECT_EQ(capsule::referencedNode(get<tt::Target>(door, 0)->entity, id), door.findNode("Frame/Switch"));
    const std::vector<aylo::ecs::Entity>& stops = get<tt::Route>(door, 0)->stops;
    ASSERT_EQ(stops.size(), 3U);
    EXPECT_EQ(capsule::referencedNode(stops[0], id), door.findNode("Frame"));
    EXPECT_EQ(capsule::referencedNode(stops[1], id), 0U);
    EXPECT_TRUE(stops[2].isNull());  // "" names no node
    EXPECT_TRUE(get<tt::Target>(door, 1)->entity.isNull());
}

TEST_F(CapsuleTextTest, WritesAnEntityFieldAsThePathOfItsNode) {
    const std::string text = R"([capsule format=1]

[node path="."]
test.text.Target = { entity = "Frame/Switch" }
test.text.Route = { stops = ["Frame", "."] }

[node path="Frame"]

[node path="Frame/Switch"]
)";
    const capsule::Capsule door = read(text);
    EXPECT_EQ(format::writeCapsule(door, world.getComponents(), capsules), text);
}

TEST_F(CapsuleTextTest, AnInstanceNodeKeepsTheReferencesOfTheInstancedRoot) {
    capsules.define(read(R"([node path="."]
test.text.Target = { entity = "Switch" }
[node path="Switch"])",
                         "actors/door.actor"));
    const capsule::Capsule level = read(R"([node path="."]
[node path="Door" instance="actors/door.actor"]
test.text.Target = {})",
                                        "scenes/level.scene");
    const aylo::ecs::Entity held = get<tt::Target>(level, 1)->entity;
    EXPECT_EQ(capsule::referencedNode(held, capsule::CapsuleId::fromPath("actors/door.actor")), 1U);
    EXPECT_FALSE(capsule::referencedNode(held, level.getId()));
    // The same as the instanced root's: not written.
    EXPECT_NE(format::writeCapsule(level, world.getComponents(), capsules).find("test.text.Target = {}"),
              std::string::npos);
}

TEST_F(CapsuleTextTest, RefusesWhatItCannotRead) {
    const std::vector<std::pair<std::string_view, std::string_view>> cases{
        {R"([node path="."]
nope.Missing = {})",
         "actors/test.actor:2:1: unknown component 'nope.Missing'"},
        {R"([node path="."]
test.text.Health = { hp = 1 })",
         "actors/test.actor:2:22: component 'test.text.Health' has no field 'hp'"},
        {R"([node path="."]
test.text.Health = { value = "a" })",
         "actors/test.actor:2:30: field 'value' of 'test.text.Health' takes a number, not a string"},
        {R"([node path="."]
test.text.Wide = { small = 256 })",
         "actors/test.actor:2:28: field 'small' of 'test.text.Wide' takes a whole number from 0 to 255, not 256"},
        {R"([node path="."]
test.text.Pose = { position = (1) })",
         "actors/test.actor:2:31: field 'position' of 'test.text.Pose' takes a vector of 2, not 1"},
        {R"([node path="Boss"])", R"(actors/test.actor:1:12: the first node is the root: path=".")"},
        {"[node path=\".\"]\n[node path=\"A/B\"]", "actors/test.actor:2:12: 'A/B' has no parent node 'A' above it"},
        {"[node path=\".\"]\n[node path=\"A\"]\n[node path=\"A\"]",
         "actors/test.actor:3:12: Capsule 'actors/test.actor': '.' already has a child named 'A'"},
        {"[node path=\".\"]\n[node path=\"A\" side=up]",
         "actors/test.actor:2:21: unknown side 'up': expected server, client or both"},
        {"[node path=\".\" side=client]",
         "actors/test.actor:1:21: the root is spawned on every side: it takes no 'side'"},
        {"[node path=\".\"]\ntest.text.Target = { entity = 1 }",
         "actors/test.actor:2:31: field 'entity' of 'test.text.Target' takes a string, not a number"},
        {"[node path=\".\"]\ntest.text.Target = { entity = \"Door\" }",
         "actors/test.actor:2:31: field 'entity' of 'test.text.Target' names no node 'Door' of this capsule"},
        {"[capsule format=2]", "actors/test.actor:1:17: format 2 is not known: this engine reads format 1"},
        {"[node path=\".\"]\ntest.text.Health = {}\ntest.text.Health = {}",
         "actors/test.actor:3:1: component 'test.text.Health' is set twice on this node"},
        {"[node path=\".\"]\ntest.text.Label = { text = \"open }",
         "actors/test.actor:2:28: this string has no closing quote"},
        {"[node path=\".\"] @", "actors/test.actor:1:17: unexpected character '@'"},
        {"[scene]", "actors/test.actor:1:2: unknown section 'scene': expected 'capsule' or 'node'"},
        {"[node]",
         R"(actors/test.actor:1:1: a [node] needs a path: path="." for the root, path="Boss/Turret" below it)"},
        {"[node path=\".\"]\ntest.text.Health = { value = 1",
         "actors/test.actor:2:31: expected ',' or '}' to end the fields of 'test.text.Health', found the end of the "
         "file"},
    };
    for (const auto& [text, message] : cases) {
        EXPECT_EQ(errorOf(text), message) << text;
    }
}

TEST(CapsuleText, KnowsTheExtensionsOfCapsuleFiles) {
    EXPECT_TRUE(format::isCapsuleFile("scenes/level1.scene"));
    EXPECT_TRUE(format::isCapsuleFile("actors/bydo.actor"));
    EXPECT_TRUE(format::isCapsuleFile("misc/thing.capsule"));
    EXPECT_FALSE(format::isCapsuleFile("sprites/ship.png"));
    EXPECT_FALSE(format::isCapsuleFile("actors/bydo.actor.bak"));
}

TEST_F(CapsuleTextTest, WritesFloatsInTheirShortestExactForm) {
    const std::vector<std::pair<std::string_view, std::string_view>> cases{
        {"-40", "-40"}, {"0.5", "0.5"}, {"0.1", "0.1"}, {"1e-7", "1e-07"}, {"1e20", "1e+20"}, {"-0", "0"},
    };
    for (const auto& [given, written] : cases) {
        const capsule::Capsule read =
            this->read(std::format("[node path=\".\"]\ntest.text.Pose = {{ rotation = {} }}\n", given));
        const std::string text = format::writeCapsule(read, world.getComponents(), capsules);
        const std::string expected = std::format("rotation = {} }}", written);
        EXPECT_TRUE(text.contains(expected) || written == "0") << text;
    }
}

namespace aylo::test::capsule_text {
/// @brief An enum whose values have names.
enum class Stance : std::uint8_t { kIdle, kGuard, kCharge };
}  // namespace aylo::test::capsule_text

template <>
struct aylo::ecs::FieldTypeOf<aylo::test::capsule_text::Stance>
    : std::integral_constant<aylo::ecs::FieldType, aylo::ecs::FieldType::kU8> {};
template <>
struct aylo::ecs::FieldEnumNames<aylo::test::capsule_text::Stance> {
    static constexpr std::array<std::string_view, 3> kNames{"idle", "guard", "charge"};
};

namespace aylo::test::capsule_text {
struct Guard {
    Stance stance{Stance::kIdle};
    Stance fallback{Stance::kIdle};
};
AYLO_ECS_COMPONENT(Guard, "test.text.Guard", stance, fallback);
}  // namespace aylo::test::capsule_text

TEST_F(CapsuleTextTest, ReadsAnEnumByNameOrNumberAndWritesItsName) {
    static_cast<void>(world.getComponents().registerType<tt::Guard>());

    const capsule::Capsule read = this->read(R"([node path="."]
test.text.Guard = { stance = "charge", fallback = 1 })");

    EXPECT_EQ(get<tt::Guard>(read, 0)->stance, tt::Stance::kCharge);
    EXPECT_EQ(get<tt::Guard>(read, 0)->fallback, tt::Stance::kGuard);
    EXPECT_EQ(format::writeCapsule(read, world.getComponents(), capsules), R"([capsule format=1]

[node path="."]
test.text.Guard = { stance = "charge", fallback = "guard" }
)");
}

TEST_F(CapsuleTextTest, RefusesAnEnumNameItDoesNotHave) {
    static_cast<void>(world.getComponents().registerType<tt::Guard>());

    const std::string message = errorOf(R"([node path="."]
test.text.Guard = { stance = "sleep" })");

    EXPECT_NE(
        message.find(R"(field 'stance' of 'test.text.Guard' takes one of "idle", "guard", "charge", not "sleep")"),
        std::string::npos)
        << message;
}

TEST_F(CapsuleTextTest, ReadsALengthWithItsUnitAndWritesItBackSo) {
    // A length is written as a script writes it, so an interface is a capsule someone writes by hand (#168).
    static_cast<void>(world.getComponents().registerType<aylo::plugins::ui::UiNode>());

    const capsule::Capsule read = this->read(R"([node path="."]
aylo.UiNode = { width = "60%", height = "auto", left = 40, top = "12px", right = "-2.5%", minWidth = (5, 1) })");

    using aylo::plugins::ui::UiLength;
    const auto* node = get<aylo::plugins::ui::UiNode>(read, 0);
    ASSERT_NE(node, nullptr);
    EXPECT_EQ(node->width.value, 60.0F);
    EXPECT_EQ(node->width.unit, UiLength::percent(0.0F).unit);
    EXPECT_EQ(node->height.unit, UiLength{}.unit);
    EXPECT_EQ(node->left.value, 40.0F);
    EXPECT_EQ(node->left.unit, UiLength::px(0.0F).unit);
    EXPECT_EQ(node->top.value, 12.0F);
    EXPECT_EQ(node->top.unit, UiLength::px(0.0F).unit);
    EXPECT_EQ(node->right.value, -2.5F);
    EXPECT_EQ(node->minWidth.value, 5.0F) << "the vector of the number and the unit still reads";
    EXPECT_EQ(node->minWidth.unit, UiLength::px(0.0F).unit);
    EXPECT_EQ(format::writeCapsule(read, world.getComponents(), capsules), R"([capsule format=1]

[node path="."]
aylo.UiNode = { width = "60%", minWidth = 5, left = 40, top = 12, right = "-2.5%" }
)");
}

TEST_F(CapsuleTextTest, RefusesALengthWithoutAUnitItKnows) {
    static_cast<void>(world.getComponents().registerType<aylo::plugins::ui::UiNode>());

    for (const auto& [text, part] : {std::pair{R"(aylo.UiNode = { width = "wide" })", R"(not "wide")"},
                                     std::pair{R"(aylo.UiNode = { width = "50em" })", R"(not "50em")"},
                                     std::pair{R"(aylo.UiNode = { width = true })", "not a boolean"}}) {
        const std::string message = errorOf(std::format("[node path=\".\"]\n{}", text));
        EXPECT_NE(message.find(R"(field 'width' of 'aylo.UiNode' takes a number, "auto" or "50%")"), std::string::npos)
            << message;
        EXPECT_NE(message.find(part), std::string::npos) << message;
    }
}

TEST_F(CapsuleTextTest, KeepsASwitchedOffNode) {
    static_cast<void>(world.getComponents().registerType<aylo::ecs::Disabled>());
    const capsule::Capsule first = read(R"([node path="."]
[node path="Light"]
aylo.Disabled = {})");
    EXPECT_TRUE(first.getNodes()[1].values.has(*world.getComponents().find("aylo.Disabled")));
    EXPECT_NE(format::writeCapsule(first, world.getComponents(), capsules).find("aylo.Disabled = {}"),
              std::string::npos);
}

TEST_F(CapsuleTextTest, AComponentWithoutACppTypeStartsFromItsDefaultBytes) {
    // A component declared in Luau: its defaults are the type's bytes, and the fields the file leaves out keep them
    // (issue #151).
    aylo::ecs::ComponentInfo info;
    info.type = aylo::ecs::TypeInfo{.name = "test.text.Scripted",
                                    .size = 8,
                                    .alignment = 4,
                                    .fields = {{.name = "value", .type = aylo::ecs::FieldType::kI32, .offset = 0},
                                               {.name = "other", .type = aylo::ecs::FieldType::kI32, .offset = 4}}};
    const std::array<std::int32_t, 2> defaults{5, 7};
    info.type.defaults.resize(sizeof(defaults));
    std::memcpy(info.type.defaults.data(), defaults.data(), sizeof(defaults));
    const auto id = world.getComponents().registerType(std::move(info));
    ASSERT_TRUE(id);
    const capsule::Capsule read = this->read(R"([node path="."]
test.text.Scripted = { other = 2 })");
    const std::span<const std::byte> bytes = read.getNodes()[0].values.get(*id);
    ASSERT_EQ(bytes.size(), 8U);
    std::array<std::int32_t, 2> stored{};
    std::memcpy(stored.data(), bytes.data(), sizeof(stored));
    EXPECT_EQ(stored, (std::array<std::int32_t, 2>{5, 2}));
}
