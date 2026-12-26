/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** PhysicsGeometryTests
*/

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/time/Time.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/FileSource.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/ColliderAssets.hpp"
#include "plugins/physics/MoveAndSlide.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/PhysicsSettings.hpp"
#include "plugins/physics/PhysicsWorld.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/physics/exceptions/PhysicsExceptions.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
using aylo::core::asset::AssetId;
using aylo::core::asset::exceptions::AssetLoadException;
using aylo::ecs::Entity;
using aylo::plugins::physics::BodyType;
using aylo::plugins::physics::Collider3D;
using aylo::plugins::physics::ColliderAssets;
using aylo::plugins::physics::ColliderAssetState;
using aylo::plugins::physics::ColliderHeights;
using aylo::plugins::physics::PhysicsPlugin;
using aylo::plugins::physics::PhysicsSettings;
using aylo::plugins::physics::PhysicsWorld;
using aylo::plugins::physics::RigidBody;
using aylo::plugins::physics::Shape3DType;
using aylo::plugins::physics::Slide3DResult;
using aylo::plugins::physics::exceptions::PhysicsException;
using aylo::plugins::transform::Transform3D;

constexpr float kTolerance = 0.02F;
constexpr float kFixedDelta = 1.0F / 60.0F;

/// @brief A level as one mesh: a floor at y = 0 from x = -10 to 2, a ramp up to y = 2 at x = 6, then a floor to x = 12.
/// Counter-clockwise seen from above.
constexpr std::string_view kLevel = R"(o level
v -10 0 5
v 2 0 5
v 2 0 -5
v -10 0 -5
v 6 2 5
v 6 2 -5
v 12 2 5
v 12 2 -5
f 1 2 3 4
f 2 5 6 3
f 5 7 8 6
)";

/// @return A grey TGA image of @p width by @p height, one byte per pixel of @p pixels, row by row from the top.
std::string greyTga(std::uint8_t width, std::uint8_t height, std::string_view pixels) {
    std::string file(18, '\0');
    file.at(2) = 3;  // uncompressed grey
    file.at(12) = static_cast<char>(width);
    file.at(14) = static_cast<char>(height);
    file.at(16) = 8;     // bits per pixel
    file.at(17) = 0x20;  // the first row is the top one
    return file + std::string{pixels};
}

/// @brief The assets of a test, held in memory, which counts how many times a file is read.
class CountingAssets final : public aylo::core::vfs::FileSource {
  public:
    explicit CountingAssets(std::map<std::string, std::string> files) : _files{std::move(files)} {}

    [[nodiscard]] std::string read(std::string_view path) const override {
        ++reads;
        const auto found = _files.find(std::string{path});
        if (found == _files.end()) {
            throw AssetLoadException{std::format("no '{}' in memory", path)};
        }
        return found->second;
    }
    [[nodiscard]] bool exists(std::string_view path) const noexcept override {
        return _files.contains(std::string{path});
    }
    [[nodiscard]] std::vector<std::string> list(std::string_view /*folder*/) const override { return {}; }
    [[nodiscard]] std::optional<std::filesystem::path> directory() const override { return std::nullopt; }

    mutable int reads = 0;

  private:
    std::map<std::string, std::string> _files;  ///< The files, by path.
};

/// @brief An App with the physics on a set of files, ticked by hand one fixed step at a time.
class GeometryApp {
  public:
    std::shared_ptr<CountingAssets> files = std::make_shared<CountingAssets>(std::map<std::string, std::string>{
        {"level.obj", std::string{kLevel}},
        {"broken.obj", "v 0 0 0\n"},
        {"hills.tga", greyTga(3, 2, std::string_view{"\x00\x00\xff\x00\x00\xff", 6})},
        {"broken.png", "not an image"},
    });

    GeometryApp() {
        _app.getWorld().getResources().insert(aylo::plugins::AssetDirectory{.path = {}, .source = files});
        _app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        _app.addPlugin(PhysicsPlugin{PhysicsSettings{
            .maxBodies = 16, .maxBodyPairs = 64, .maxContactConstraints = 64, .tempAllocatorBytes = 1024 * 1024}});
        _app.getWorld().getResources().insert(aylo::ecs::Time{.fixedDelta = kFixedDelta});
    }

    [[nodiscard]] aylo::ecs::World& world() noexcept { return _app.getWorld(); }
    [[nodiscard]] PhysicsWorld& physics() { return *world().getResources().getMut<PhysicsWorld>(); }
    [[nodiscard]] ColliderAssets& assets() { return *world().getResources().getMut<ColliderAssets>(); }

    /// @return A new entity with @p components.
    template <typename... Components>
    Entity spawn(Components... components) {
        const Entity entity = world().spawn();
        (world().getComponents().add(entity, components), ...);
        return entity;
    }
    /// @return A new entity colliding with a mesh, scaled by @p scale.
    Entity spawnMesh(const std::string& path, const glm::vec3& scale = glm::vec3{1.0F}) {
        return spawn(Transform3D{},
                     Collider3D{.shape = Shape3DType::kMesh, .size = scale, .asset = assets().load(path)});
    }

    void tick(int count = 1) {
        for (int index = 0; index < count; ++index) {
            _app.getSchedules().run(aylo::ecs::Phase::kFixedUpdate);
        }
    }

    /// @return The height of the 3D body under (@p x, @p z); nothing when there is none.
    [[nodiscard]] std::optional<float> heightAt(float x, float z = 0.0F) {
        const auto hit = physics().raycast3D({x, 50.0F, z}, {0.0F, -1.0F, 0.0F}, 100.0F);
        return hit ? std::optional{hit->point.y} : std::nullopt;
    }

  private:
    aylo::ecs::App _app;
};
}  // namespace

TEST(ColliderAssets, ReadsAFileOnceWhenABodyNeedsIt) {
    GeometryApp app;
    const AssetId level = app.assets().load("level.obj");
    EXPECT_EQ(level, AssetId::fromPath("level.obj"));
    EXPECT_EQ(app.assets().load("./level.obj"), level);
    app.tick();
    EXPECT_EQ(app.files->reads, 0);  // asked for, by no body yet
    EXPECT_EQ(app.assets().get(level)->state, ColliderAssetState::kQueued);

    app.spawnMesh("level.obj");
    app.spawnMesh("level.obj", {2.0F, 1.0F, 1.0F});
    app.tick(2);

    EXPECT_EQ(app.files->reads, 1);
    ASSERT_NE(app.assets().get(level)->mesh, nullptr);
    EXPECT_EQ(app.assets().get(level)->mesh->indices.size(), 18U);  // three quads
}

TEST(ColliderAssets, RefusesAFileThatIsNoGeometry) {
    ColliderAssets assets;
    EXPECT_THROW(static_cast<void>(assets.load("steps.ogg")), AssetLoadException);
    EXPECT_TRUE(ColliderAssets::isColliderFile("a/Level.GLB"));
    EXPECT_TRUE(ColliderAssets::isHeightImage("a/hills.PNG"));
    EXPECT_FALSE(ColliderAssets::isHeightImage("a/level.glb"));
}

TEST(ColliderAssets, ChecksTheHeightsItIsGiven) {
    ColliderAssets assets;
    const auto add = [&assets](std::uint32_t columns, std::uint32_t rows, std::vector<float> heights) {
        static_cast<void>(
            assets.add("test", ColliderHeights{.columns = columns, .rows = rows, .heights = std::move(heights)}));
    };
    EXPECT_THROW(add(1, 2, {0.0F, 0.0F}), AssetLoadException);
    EXPECT_THROW(add(2, 2, {0.0F, 0.0F, 0.0F}), AssetLoadException);
    EXPECT_THROW(add(2, 2, {0.0F, 0.0F, 0.0F, std::numeric_limits<float>::infinity()}), AssetLoadException);
    EXPECT_THROW(add(aylo::plugins::physics::kMaxHeightFieldSide + 1, 2, {}), AssetLoadException);
    EXPECT_NO_THROW(add(2, 2, {0.0F, 0.0F, 1.0F, 1.0F}));
}

TEST(ColliderAssets, ReadsTheBrightnessOfAnImage) {
    const std::string image = greyTga(3, 2, std::string_view{"\x00\x80\xff\x00\x80\xff", 6});
    const ColliderHeights heights = aylo::plugins::physics::decodeHeights("test", std::as_bytes(std::span{image}));
    EXPECT_EQ(heights.columns, 3U);
    EXPECT_EQ(heights.rows, 2U);
    ASSERT_EQ(heights.heights.size(), 6U);
    EXPECT_FLOAT_EQ(heights.heights.at(0), 0.0F);
    EXPECT_NEAR(heights.heights.at(1), 0.5F, 0.01F);
    EXPECT_FLOAT_EQ(heights.heights.at(5), 1.0F);
}

TEST(ColliderAssets, ACapsuleThatNamesAModelAsksForIt) {
    GeometryApp app;
    const auto* loaders = app.world().getResources().get<aylo::plugins::AssetLoaders>();
    ASSERT_NE(loaders, nullptr);
    EXPECT_TRUE(loaders->load("level.obj"));
    EXPECT_NE(app.assets().get(AssetId::fromPath("level.obj")), nullptr);
}

TEST(PhysicsGeometry, AMeshIsTouchedOnItsTriangles) {
    GeometryApp app;
    const Entity level = app.spawnMesh("level.obj");
    app.tick();

    const auto hit = app.physics().raycast3D({4.0F, 10.0F, 0.0F}, {0.0F, -1.0F, 0.0F}, 20.0F);
    ASSERT_TRUE(hit);
    EXPECT_EQ(hit->entity, level);
    EXPECT_NEAR(hit->point.y, 1.0F, kTolerance);  // half way up the ramp
    EXPECT_LT(hit->normal.x, 0.0F);
    EXPECT_NEAR(app.heightAt(-5.0F).value_or(-1.0F), 0.0F, kTolerance);
    EXPECT_NEAR(app.heightAt(10.0F).value_or(-1.0F), 2.0F, kTolerance);
    EXPECT_FALSE(app.heightAt(20.0F));
}

TEST(PhysicsGeometry, AMeshIsScaledByItsSizeAndMovedByItsOffset) {
    GeometryApp app;
    app.spawn(Transform3D{.position = {0.0F, 1.0F, 0.0F}}, Collider3D{.shape = Shape3DType::kMesh,
                                                                      .size = {2.0F, 3.0F, 1.0F},
                                                                      .offset = {0.0F, 0.5F, 0.0F},
                                                                      .asset = app.assets().load("level.obj")});
    app.tick();
    EXPECT_NEAR(app.heightAt(20.0F).value_or(-1.0F), 1.5F + 6.0F, kTolerance);
}

TEST(PhysicsGeometry, ABallRestsOnAMesh) {
    GeometryApp app;
    app.spawnMesh("level.obj");
    const Entity ball =
        app.spawn(Transform3D{.position = {-5.0F, 2.0F, 0.0F}},
                  Collider3D{.shape = Shape3DType::kSphere, .radius = 0.5F}, RigidBody{.angularDamping = 0.5F});
    app.tick(180);
    EXPECT_NEAR(app.world().getComponents().get<Transform3D>(ball)->position.y, 0.5F, kTolerance);
}

TEST(PhysicsGeometry, ACharacterWalksOverAMeshLevel) {
    GeometryApp app;
    app.spawnMesh("level.obj");
    const Collider3D player{.shape = Shape3DType::kCapsule, .radius = 0.3F, .halfHeight = 0.6F};
    app.tick();

    Slide3DResult result{.position = {-2.0F, 0.95F, 0.0F}};
    int grounded = 0;
    constexpr int kTicks = 120;
    for (int tick = 0; tick < kTicks; ++tick) {  // 0.1 m per tick, up the ramp and on the upper floor
        result = aylo::plugins::physics::moveAndSlide3D(app.physics(), player, result.position, {0.1F, -0.05F, 0.0F});
        grounded += result.grounded ? 1 : 0;
    }

    EXPECT_GT(result.position.x, 8.0F);
    EXPECT_NEAR(result.position.y, 2.9F, 0.05F);  // standing on the upper floor
    EXPECT_NEAR(result.position.z, 0.0F, kTolerance);
    EXPECT_GE(grounded, kTicks - 2);  // never bumped off by the edges between the triangles
}

TEST(PhysicsGeometry, AnImageIsATerrain) {
    GeometryApp app;
    app.spawn(Transform3D{}, Collider3D{.shape = Shape3DType::kHeightfield,
                                        .size = {20.0F, 4.0F, 10.0F},
                                        .asset = app.assets().load("hills.tga")});
    app.tick();
    // Black, black, white over 20 m: flat at the bottom of the box, then up to its top.
    EXPECT_NEAR(app.heightAt(-5.0F).value_or(9.0F), -2.0F, kTolerance);
    EXPECT_NEAR(app.heightAt(5.0F).value_or(9.0F), 0.0F, kTolerance);
    EXPECT_NEAR(app.heightAt(9.99F).value_or(9.0F), 2.0F, kTolerance);
    EXPECT_NEAR(app.heightAt(9.0F, 4.9F).value_or(9.0F), 1.6F, kTolerance);
    EXPECT_FALSE(app.heightAt(10.5F));  // the padding of Jolt's square grid is a hole
    EXPECT_FALSE(app.heightAt(0.0F, 5.5F));
}

TEST(PhysicsGeometry, HeightsMadeByTheGameKeepTheirRowsAndColumns) {
    GeometryApp app;
    // 5 columns by 3 rows: only the third row (+Z), fourth column is raised.
    std::vector<float> heights(15, 0.0F);
    heights.at((2 * 5) + 3) = 1.0F;
    const AssetId bump = app.assets().add("bump", ColliderHeights{.columns = 5, .rows = 3, .heights = heights});
    app.spawn(Transform3D{}, Collider3D{.shape = Shape3DType::kHeightfield, .size = {8.0F, 2.0F, 4.0F}, .asset = bump});
    app.tick();
    EXPECT_NEAR(app.heightAt(2.0F, 1.99F).value_or(9.0F), 1.0F, kTolerance);
    EXPECT_NEAR(app.heightAt(-2.0F, 1.99F).value_or(9.0F), -1.0F, kTolerance);
    EXPECT_NEAR(app.heightAt(2.0F, -1.99F).value_or(9.0F), -1.0F, kTolerance);
}

TEST(PhysicsGeometry, ADynamicMeshIsRefusedWithoutStoppingTheGame) {
    GeometryApp app;
    const Entity level = app.spawnMesh("level.obj");
    app.world().getComponents().add(level, RigidBody{.type = BodyType::kDynamic});
    testing::internal::CaptureStderr();
    app.tick(3);
    const std::string log = testing::internal::GetCapturedStderr();

    EXPECT_FALSE(app.physics().findBody(level));
    EXPECT_NE(log.find("cannot be a dynamic body"), std::string::npos) << log;
    EXPECT_EQ(log.find("has no body"), log.rfind("has no body")) << log;  // said once, not every tick

    app.world().getComponents().add(level, RigidBody{.type = BodyType::kKinematic});
    app.tick();
    EXPECT_TRUE(app.physics().findBody(level));
}

TEST(PhysicsGeometry, ABodyWaitsForItsAsset) {
    GeometryApp app;
    const Entity level =
        app.spawn(Transform3D{}, Collider3D{.shape = Shape3DType::kMesh, .asset = AssetId::fromPath("level.obj")});
    testing::internal::CaptureStderr();
    app.tick();
    EXPECT_NE(testing::internal::GetCapturedStderr().find("engine.assets.collider"), std::string::npos);
    EXPECT_FALSE(app.physics().findBody(level));

    static_cast<void>(app.assets().load("level.obj"));
    app.tick();
    EXPECT_TRUE(app.physics().findBody(level));
}

TEST(PhysicsGeometry, AnUnreadableFileSaysWhy) {
    GeometryApp app;
    const auto reasonOf = [&app](Shape3DType shape, const std::string& path) {
        app.spawn(Transform3D{}, Collider3D{.shape = shape, .asset = app.assets().load(path)});
        testing::internal::CaptureStderr();
        app.tick();
        return testing::internal::GetCapturedStderr();
    };
    EXPECT_NE(reasonOf(Shape3DType::kMesh, "missing.glb").find("missing.glb"), std::string::npos);
    EXPECT_NE(reasonOf(Shape3DType::kMesh, "broken.obj").find("broken.obj"), std::string::npos);
    EXPECT_NE(reasonOf(Shape3DType::kHeightfield, "broken.png").find("cannot decode"), std::string::npos);
    EXPECT_NE(reasonOf(Shape3DType::kHeightfield, "level.obj").find("not a height field"), std::string::npos);
    EXPECT_NE(reasonOf(Shape3DType::kMesh, "hills.tga").find("not a model"), std::string::npos);
}

TEST(PhysicsGeometry, AMeshCannotBeSweptThroughTheWorld) {
    GeometryApp app;
    app.spawnMesh("level.obj");
    app.tick();
    const Collider3D mesh{.shape = Shape3DType::kMesh, .asset = AssetId::fromPath("level.obj")};
    EXPECT_THROW(static_cast<void>(app.physics().overlap3D(mesh, glm::vec3{0.0F}, {0.0F, 0.0F, 0.0F, 1.0F})),
                 PhysicsException);
}
