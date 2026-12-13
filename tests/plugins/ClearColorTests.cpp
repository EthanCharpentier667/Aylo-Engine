/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ClearColorTests
*/

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "FakeBackend.hpp"
#include "aylo/contract/renderer/drawing/Color.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "core/config/Settings.hpp"
#include "core/config/exceptions/ConfigExceptions.hpp"
#include "plugins/graphics/GraphicsResources.hpp"

namespace {
/// @return A `graphics` section whose `clearColor` is @p rgba.
aylo::core::config::Settings clearColorSection(std::vector<double> rgba) {
    aylo::core::config::Settings settings;
    settings.set("clearColor", std::move(rgba));
    return settings;
}
}  // namespace

TEST(ClearColor, KeepsTheDefaultWithoutTheSetting) {
    EXPECT_EQ(aylo::plugins::graphics::ClearColor::fromSettings({}).value, aylo::plugins::graphics::ClearColor{}.value);
}

TEST(ClearColor, ReadsAnOpaqueOrATranslucentColour) {
    EXPECT_EQ(aylo::plugins::graphics::ClearColor::fromSettings(clearColorSection({0.1, 0.2, 0.3})).value,
              (aylo::contract::renderer::Color{0.1F, 0.2F, 0.3F, 1.0F}));
    EXPECT_EQ(aylo::plugins::graphics::ClearColor::fromSettings(clearColorSection({0.1, 0.2, 0.3, 0.5})).value,
              (aylo::contract::renderer::Color{0.1F, 0.2F, 0.3F, 0.5F}));
}

TEST(ClearColor, RefusesAWrongColourOrAnUnknownKey) {
    using aylo::core::config::exceptions::SettingsException;
    using aylo::plugins::graphics::ClearColor;
    EXPECT_THROW(static_cast<void>(ClearColor::fromSettings(clearColorSection({0.1, 0.2}))), SettingsException);
    EXPECT_THROW(static_cast<void>(ClearColor::fromSettings(clearColorSection({0.1, 0.2, 1.5}))), SettingsException);
    EXPECT_THROW(static_cast<void>(ClearColor::fromSettings(clearColorSection({-0.1, 0.2, 0.3}))), SettingsException);
    aylo::core::config::Settings typo;
    typo.set("clearColour", std::vector<double>{0.1, 0.2, 0.3});
    EXPECT_THROW(static_cast<void>(ClearColor::fromSettings(typo)), SettingsException);
}

TEST(ClearColor, TheGraphicsPluginClearsWithTheColourOfTheSettings) {
    auto state = std::make_shared<aylo::test::plugins::FakeBackendState>();
    aylo::core::config::Settings settings = aylo::test::plugins::makeFakeSettings();
    settings.set("graphics.clearColor", std::vector<double>{0.25, 0.5, 0.75});
    aylo::ecs::App app{aylo::ecs::RunMode::kClient};
    aylo::test::plugins::addDrawingPlugins(app, aylo::test::plugins::makeFakeRegistry(state), settings);
    app.runFrame();
    EXPECT_EQ(state->clearColor, (aylo::contract::renderer::Color{0.25F, 0.5F, 0.75F, 1.0F}));
}
