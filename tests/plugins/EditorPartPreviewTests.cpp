/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** EditorPartPreviewTests
*/

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SkinnedModels.hpp"
#include "TestModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/anim/AnimationPreview.hpp"
#include "editor/anim/PartPreview.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
namespace anim = aylo::editor::anim;
using aylo::plugins::animation::Animator;
using aylo::plugins::animation::AnimGraph;

constexpr std::string_view kGraph = R"([parameter name="pace" type=float]
[state name="idle" clip="Turn"]
[layer name="top"]
[state name="move" x="pace"]
motion = { clip="Turn", x=1 }
motion = { clip="Walk", x=3 }
)";

/// @brief An App with the animations, the root motion model (clips Walk and Turn) in its assets, and a model that plays
/// a part of a graph.
class PartPreviewTest : public ::testing::Test {
  protected:
    void SetUp() override {
        folder.write("models/walker.glb", aylo::test::plugins::bytesOf(aylo::test::plugins::kRootWalkGlb));
        app.insertResource(aylo::plugins::AssetDirectory{.path = folder.root()});
        app.addPlugin(aylo::plugins::transform::TransformPlugin{});
        app.addPlugin(aylo::plugins::capsule::CapsulePlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        app.finishPlugins();
        std::string error;
        std::optional<anim::PartPreview> shown = anim::previewPart(world(), "models/walker.glb", error);
        ASSERT_TRUE(shown) << error;
        part = *shown;
    }

    aylo::ecs::World& world() { return app.getWorld(); }
    const Animator& animator() { return *world().getComponents().get<Animator>(part.model.animated); }

    static std::shared_ptr<const AnimGraph> graphOf(std::string_view text) {
        return std::make_shared<const AnimGraph>(aylo::plugins::animation::readAnimGraph(text, "walker.animgraph"));
    }

    aylo::test::plugins::AssetsFolder folder;
    aylo::ecs::App app;
    anim::PartPreview part;
};
}  // namespace

TEST_F(PartPreviewTest, ABlendOfALayerPlaysAloneAwayFromTheAnimationPanel) {
    const auto graph = graphOf(kGraph);
    EXPECT_EQ(world().getComponents().get<aylo::plugins::transform::Transform3D>(part.model.anchor)->position,
              anim::kPartOrigin);
    anim::playState(world(), part, graph, 1);
    app.runFrame();
    EXPECT_EQ(animator().state, graph->states.at(1).id);
    EXPECT_TRUE(animator().layerStates.empty());  // the whole body plays it, over nothing

    EXPECT_EQ(anim::weightsOf(world(), part), (std::vector<float>{1.0F, 0.0F}));
    anim::setGraphParameter(world(), part.model, graph->parameters.at(0), 2.5F);
    const std::vector<float> weights = anim::weightsOf(world(), part);
    ASSERT_EQ(weights.size(), 2U);
    EXPECT_FLOAT_EQ(weights.at(0), 0.25F);
    EXPECT_FLOAT_EQ(weights.at(1), 0.75F);
}

TEST_F(PartPreviewTest, AnEditedBlendGoesOnWithItsParameters) {
    const auto graph = graphOf(kGraph);
    anim::playState(world(), part, graph, 1);
    anim::setGraphParameter(world(), part.model, graph->parameters.at(0), 2.0F);
    app.runFrame();
    anim::scrub(world(), part.model, 0.5F);

    AnimGraph moved = *graph;
    moved.states.at(1).motions.at(1).x = 2.0F;
    const auto edited = std::make_shared<const AnimGraph>(moved);
    anim::playState(world(), part, edited, 1);
    EXPECT_FLOAT_EQ(anim::timeOf(world(), part.model), 0.5F);
    EXPECT_FLOAT_EQ(anim::graphParameter(world(), part.model, graph->parameters.at(0)), 2.0F);
    EXPECT_EQ(anim::weightsOf(world(), part), (std::vector<float>{0.0F, 1.0F}));

    anim::playState(world(), part, edited, 0);  // another state starts from its start, the parameters as they were
    app.runFrame();
    EXPECT_EQ(animator().state, graph->states.at(0).id);
    EXPECT_LT(anim::timeOf(world(), part.model), 0.25F);
    EXPECT_FLOAT_EQ(anim::graphParameter(world(), part.model, graph->parameters.at(0)), 2.0F);
    EXPECT_TRUE(anim::weightsOf(world(), part).empty());
}

TEST_F(PartPreviewTest, AStateThatDoesNotLoopStartsAgainAndPauseHoldsIt) {
    const auto graph = graphOf("[state name=\"turn\" clip=\"Turn\" loop=false]\n");
    anim::playState(world(), part, graph, 0);
    app.runFrame();
    anim::scrub(world(), part.model, 1000.0F);
    app.runFrame();
    EXPECT_FALSE(anim::isPlaying(world(), part.model));
    anim::updatePart(world(), part);
    EXPECT_TRUE(anim::isPlaying(world(), part.model));
    EXPECT_FLOAT_EQ(anim::timeOf(world(), part.model), 0.0F);

    part.playing = false;
    anim::scrub(world(), part.model, 0.25F);
    anim::updatePart(world(), part);
    app.runFrame();
    EXPECT_FLOAT_EQ(anim::timeOf(world(), part.model), 0.25F);
}

TEST(PartPreviewAxisTest, ASliderGoesFromTheFirstMotionToTheLast) {
    const AnimGraph graph = aylo::plugins::animation::readAnimGraph(R"([parameter name="x" type=float]
[parameter name="y" type=float]
[state name="move" x="x" y="y"]
motion = { clip="a", x=2, y=1 }
motion = { clip="b", x=-1, y=1 }
motion = { clip="c", x=0, y=1 }
)",
                                                                    "a.animgraph");
    const anim::AxisRange first = anim::rangeOf(graph.states.at(0), false);
    EXPECT_FLOAT_EQ(first.min, -1.0F);
    EXPECT_FLOAT_EQ(first.max, 2.0F);
    const anim::AxisRange second = anim::rangeOf(graph.states.at(0), true);  // all at the same place
    EXPECT_FLOAT_EQ(second.min, 1.0F);
    EXPECT_FLOAT_EQ(second.max, 2.0F);
}
