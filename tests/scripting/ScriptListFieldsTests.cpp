/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScriptListFieldsTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ScriptProbe.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/PluginRegistry.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/time/FixedTimestep.hpp"
#include "aylo/ecs/time/TimePlugin.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/scripting/ScriptHost.hpp"
#include "aylo/scripting/component/ComponentDeclaration.hpp"
#include "aylo/scripting/component/ComponentLayout.hpp"
#include "aylo/scripting/component/ComponentRegistration.hpp"

namespace {
namespace sc = aylo::scripting::component;
using aylo::ecs::Entity;
using aylo::ecs::FieldType;

/// @brief `game.Patrol`: a speed with a default, and two lists.
sc::ComponentDeclaration makePatrol() {
    return {.name = "game.Patrol",
            .fields = {{.name = "speed", .type = FieldType::kF32, .defaultValue = {}},
                       {.name = "waypoints", .type = FieldType::kVec2, .defaultValue = {}, .list = true},
                       {.name = "doors", .type = FieldType::kEntity, .defaultValue = {}, .list = true}}};
}

/// @return The field of a type, by name.
const aylo::ecs::FieldInfo& fieldOf(const aylo::ecs::TypeInfo& type, const std::string_view name) {
    for (const aylo::ecs::FieldInfo& field : type.fields) {
        if (field.name == name) {
            return field;
        }
    }
    throw std::out_of_range{std::string{name}};
}

/// @return The values of a list field of a value, as `T`.
template <typename T>
std::vector<T> listOf(const aylo::ecs::FieldInfo& field, std::span<const std::byte> value) {
    const std::span<const std::byte> bytes = field.list->elements(value.subspan(field.offset).data());
    std::vector<T> values(bytes.size() / sizeof(T));
    if (!values.empty()) {
        std::memcpy(values.data(), bytes.data(), bytes.size());
    }
    return values;
}

/// @brief Replaces the values of a list field of a value.
template <typename T>
void assignList(const aylo::ecs::FieldInfo& field, std::span<std::byte> value, const std::vector<T>& values) {
    field.list->assign(value.subspan(field.offset).data(), std::as_bytes(std::span{values}));
}

/// @brief A value of a type built with its hooks in aligned storage, destroyed with it.
class Live {
  public:
    explicit Live(const aylo::ecs::TypeInfo& type) : _type{&type}, _storage(type.size / sizeof(std::max_align_t) + 1) {
        type.hooks.construct(_storage.data(), type.hooks.context);
    }
    ~Live() { _type->hooks.destruct(_storage.data(), _type->hooks.context); }
    Live(const Live& other) = delete;
    Live& operator=(const Live& other) = delete;
    Live(Live&& other) = delete;
    Live& operator=(Live&& other) = delete;

    [[nodiscard]] std::span<std::byte> bytes() noexcept {
        return std::as_writable_bytes(std::span{_storage}).first(_type->size);
    }

  private:
    const aylo::ecs::TypeInfo* _type;
    std::vector<std::max_align_t> _storage;
};

/// @brief A world with `game.Patrol` registered from its declaration.
struct Registered {
    aylo::ecs::World world;
    sc::ComponentLayout layout;
    const aylo::ecs::TypeInfo* type{nullptr};

    Registered() {
        auto registered = sc::registerComponent(world.getComponents(), makePatrol());
        EXPECT_TRUE(registered) << (registered ? "" : std::string{registered.error().message()});
        layout = *registered;
        type = &world.getComponents().getRegistry().findById(layout.id)->type;
    }
};
}  // namespace

TEST(ScriptListFields, AListFieldIsAVectorTheValueOwns) {
    const Registered patrol;
    EXPECT_TRUE(patrol.layout.hasLists);
    EXPECT_NE(fieldOf(*patrol.type, "waypoints").list, nullptr);
    EXPECT_EQ(fieldOf(*patrol.type, "speed").list, nullptr);
    EXPECT_NE(patrol.type->hooks.construct, nullptr);
    EXPECT_NE(patrol.type->hooks.copy, nullptr);
    EXPECT_NE(patrol.type->hookContext, nullptr);
    EXPECT_TRUE(patrol.type->defaults.empty());  // the construct hook gives them
}

TEST(ScriptListFields, ANewValueHasItsDefaultsAndEmptyLists) {
    aylo::ecs::World world;
    sc::ComponentDeclaration declaration = makePatrol();
    const float speed = 3.5F;
    declaration.fields.front().defaultValue.resize(sizeof(float));
    std::memcpy(declaration.fields.front().defaultValue.data(), &speed, sizeof(float));
    const auto layout = sc::registerComponent(world.getComponents(), declaration);
    ASSERT_TRUE(layout);
    const aylo::ecs::TypeInfo& type = world.getComponents().getRegistry().findById(layout->id)->type;

    Live value{type};

    float read = 0;
    std::memcpy(&read, value.bytes().subspan(fieldOf(type, "speed").offset).data(), sizeof(float));
    EXPECT_EQ(read, speed);
    EXPECT_TRUE(listOf<std::uint64_t>(fieldOf(type, "waypoints"), value.bytes()).empty());
}

TEST(ScriptListFields, ACopyHasListsOfItsOwn) {
    Registered patrol;
    const aylo::ecs::FieldInfo& waypoints = fieldOf(*patrol.type, "waypoints");
    Live value{*patrol.type};
    assignList(waypoints, value.bytes(), std::vector<float>{1, 2, 3, 4});
    const Entity first = patrol.world.spawn();
    const Entity second = patrol.world.spawn();
    ASSERT_TRUE(patrol.world.getComponents().add(first, patrol.layout.id, value.bytes()));
    ASSERT_TRUE(patrol.world.getComponents().add(second, patrol.layout.id, value.bytes()));

    assignList(waypoints, patrol.world.getComponents().getMut(first, patrol.layout.id), std::vector<float>{9, 9});

    EXPECT_EQ(listOf<float>(waypoints, patrol.world.getComponents().get(first, patrol.layout.id)),
              (std::vector<float>{9, 9}));
    EXPECT_EQ(listOf<float>(waypoints, patrol.world.getComponents().get(second, patrol.layout.id)),
              (std::vector<float>{1, 2, 3, 4}));
    EXPECT_EQ(listOf<float>(waypoints, value.bytes()), (std::vector<float>{1, 2, 3, 4}));
}

TEST(ScriptListFields, ListsSurviveTheStorageGrowingAndShrinking) {
    Registered patrol;
    const aylo::ecs::FieldInfo& waypoints = fieldOf(*patrol.type, "waypoints");
    std::vector<Entity> entities;
    for (std::uint32_t i = 0; i < 100; ++i) {
        Live value{*patrol.type};
        assignList(waypoints, value.bytes(), std::vector<float>{static_cast<float>(i), 0});
        entities.push_back(patrol.world.spawn());
        ASSERT_TRUE(patrol.world.getComponents().add(entities.back(), patrol.layout.id, value.bytes()));
    }
    for (std::uint32_t i = 0; i < 100; i += 2) {
        ASSERT_TRUE(patrol.world.despawn(entities.at(i)));
    }

    for (std::uint32_t i = 1; i < 100; i += 2) {
        EXPECT_EQ(listOf<float>(waypoints, patrol.world.getComponents().get(entities.at(i), patrol.layout.id)),
                  (std::vector<float>{static_cast<float>(i), 0}));
    }
}

TEST(ScriptListFields, ADespawnedEntityLeavesTheListsThatHoldIt) {
    Registered patrol;
    const aylo::ecs::FieldInfo& doors = fieldOf(*patrol.type, "doors");
    const Entity door = patrol.world.spawn();
    const Entity other = patrol.world.spawn();
    const Entity guard = patrol.world.spawn();
    Live value{*patrol.type};
    assignList(doors, value.bytes(), std::vector<Entity>{door, other});
    ASSERT_TRUE(patrol.world.getComponents().add(guard, patrol.layout.id, value.bytes()));

    ASSERT_TRUE(patrol.world.despawn(door));

    EXPECT_EQ(listOf<Entity>(doors, patrol.world.getComponents().get(guard, patrol.layout.id)),
              (std::vector<Entity>{other}));
}

TEST(ScriptListFields, RefusesAListOfStrings) {
    aylo::ecs::World world;
    sc::ComponentDeclaration declaration = makePatrol();
    declaration.fields.push_back({.name = "names", .type = FieldType::kString, .defaultValue = {}, .list = true});

    const auto layout = sc::registerComponent(world.getComponents(), declaration);

    ASSERT_FALSE(layout);
    EXPECT_NE(layout.error().message().find("cannot be a list of strings"), std::string::npos)
        << layout.error().message();
}

TEST(ScriptListFields, RefusesAnInterpolatedComponentWithAList) {
    aylo::ecs::World world;
    sc::ComponentDeclaration declaration = makePatrol();
    declaration.interpolated = true;

    const auto layout = sc::registerComponent(world.getComponents(), declaration);

    ASSERT_FALSE(layout);
    EXPECT_NE(layout.error().message().find("interpolated"), std::string::npos) << layout.error().message();
}

TEST(ScriptListFields, RefusesAnEventWithAList) {
    aylo::ecs::World world;

    const auto layout = sc::registerEvent(world.getEvents(), makePatrol());

    ASSERT_FALSE(layout);
    EXPECT_NE(layout.error().message().find("cannot have a list field"), std::string::npos) << layout.error().message();
}

namespace {
/// @brief An App with a host, a `game.Patrol` declared in Luau and one marked entity, so the systems run once a frame.
struct Script {
    aylo::ecs::App app;
    std::unique_ptr<aylo::scripting::ScriptHost> host;

    Script() {
        app.addPlugin(aylo::ecs::TimePlugin::manual(std::chrono::seconds{1}, aylo::ecs::FixedTimestep{1, 5}));
        app.getPluginRegistry().addScriptForms("test.Probe", aylo::tests::kProbeForms);
        auto created = aylo::scripting::ScriptHost::create(app, {});
        EXPECT_TRUE(created) << (created ? "" : std::string{created.error().message()});
        host = std::move(*created);
        EXPECT_EQ(run(R"(
            engine.ecs.component("game.Patrol", {
                fields = { speed = "f32", waypoints = { "vec2" }, doors = { "entity" } },
                defaults = { speed = 2 },
            })
            engine.ecs.component("game.Marker", { fields = {} })
        )"),
                  "");
        auto& components = app.getWorld().getComponents();
        EXPECT_TRUE(components.add(app.getWorld().spawn(), *components.find("game.Marker"), {}));
    }

    [[nodiscard]] std::string run(const std::string& source) const {
        const auto result = host->run("list-fields-test", source);
        return result ? std::string{} : std::string{result.error().message()};
    }
};
}  // namespace

TEST(ScriptListFields, AScriptSpawnsReadsAndPatchesAList) {
    Script script;
    ASSERT_EQ(script.run(R"(
        engine.ecs.system("game.SpawnPatrol", {
            phase = "Startup",
            run = function(ctx)
                local door = ctx.commands:spawn({ ["game.Marker"] = {} })
                probe.patrol = ctx.commands:spawn({
                    ["game.Patrol"] = { waypoints = { { x = 1, y = 2 }, { x = 3, y = 4 } }, doors = { door } },
                })
            end,
        })
        engine.ecs.system("game.ReadPatrol", {
            phase = "Update",
            query = { read = { "game.Patrol" } },
            run = function(ctx)
                for entity, patrol in ctx.query do
                    probe.count = #patrol.waypoints
                    probe.second = patrol.waypoints[2]
                    probe.speed = patrol.speed
                    probe.doors = #patrol.doors
                    if probe.count == 2 then
                        ctx.commands:patch(entity, "game.Patrol", { waypoints = { { x = 5, y = 6 } } })
                    end
                end
            end,
        })
    )"),
              "");

    script.app.runFrame();
    EXPECT_EQ(script.run("assert(probe.count == 2 and probe.second.x == 3 and probe.second.y == 4, "
                         "tostring(probe.count))"),
              "");
    EXPECT_EQ(script.run("assert(probe.speed == 2, tostring(probe.speed))"), "");
    EXPECT_EQ(script.run("assert(probe.doors == 1, tostring(probe.doors))"), "");

    script.app.runFrame();
    EXPECT_EQ(script.run("assert(probe.count == 1 and probe.second == nil, tostring(probe.count))"), "");
}

TEST(ScriptListFields, AListAComponentWasNotGivenIsEmpty) {
    Script script;
    ASSERT_EQ(script.run(R"(
        engine.ecs.system("game.SpawnPatrol", {
            phase = "Startup",
            run = function(ctx) ctx.commands:spawn({ ["game.Patrol"] = { speed = 1 } }) end,
        })
        engine.ecs.system("game.ReadPatrol", {
            phase = "Update",
            query = { read = { "game.Patrol" } },
            run = function(ctx)
                for _, patrol in ctx.query do
                    probe.count = #patrol.waypoints
                end
            end,
        })
    )"),
              "");

    script.app.runFrame();

    EXPECT_EQ(script.run("assert(probe.count == 0, tostring(probe.count))"), "");
}

TEST(ScriptListFields, AQueryWritesAListInPlace) {
    Script script;
    ASSERT_EQ(script.run(R"(
        engine.ecs.system("game.SpawnPatrol", {
            phase = "Startup",
            run = function(ctx) ctx.commands:spawn({ ["game.Patrol"] = {} }) end,
        })
        engine.ecs.system("game.GrowPatrol", {
            phase = "Update",
            query = { write = { "game.Patrol" } },
            run = function(ctx)
                for _, patrol in ctx.query do
                    local points = patrol.waypoints
                    points[#points + 1] = { x = #points, y = 0 }
                    patrol.waypoints = points
                    probe.count = #patrol.waypoints
                end
            end,
        })
    )"),
              "");

    script.app.runFrame();
    script.app.runFrame();
    script.app.runFrame();

    EXPECT_EQ(script.run("assert(probe.count == 3, tostring(probe.count))"), "");
}

TEST(ScriptListFields, RefusesBadListDeclarations) {
    const Script script;

    const std::string twoTypes =
        script.run(R"(engine.ecs.component("game.Bad", { fields = { points = { "vec2", "f32" } } }))");
    const std::string noType = script.run(R"(engine.ecs.component("game.Bad", { fields = { points = {} } }))");
    const std::string unknown = script.run(R"(engine.ecs.component("game.Bad", { fields = { points = { "vec9" } } }))");
    const std::string strings =
        script.run(R"(engine.ecs.component("game.Bad", { fields = { names = { "string" } } }))");
    const std::string defaulted = script.run(
        R"(engine.ecs.component("game.Bad", { fields = { points = { "vec2" } }, defaults = { points = {} } }))");
    const std::string event = script.run(R"(engine.ecs.event("game.BadEvent", { fields = { points = { "vec2" } } }))");

    EXPECT_NE(twoTypes.find("must name the type of its values once"), std::string::npos) << twoTypes;
    EXPECT_NE(noType.find("must name the type of its values once"), std::string::npos) << noType;
    EXPECT_NE(unknown.find("unknown type 'vec9'"), std::string::npos) << unknown;
    EXPECT_NE(strings.find("cannot be a list of strings"), std::string::npos) << strings;
    EXPECT_NE(defaulted.find("takes no default"), std::string::npos) << defaulted;
    EXPECT_NE(event.find("cannot have a list field"), std::string::npos) << event;
}
