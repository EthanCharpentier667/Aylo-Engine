/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** World3DFormatTests
*/

#include <gtest/gtest.h>

#include <string>
#include <vulkan/vulkan.hpp>

#include "aylo/contract/renderer/RendererRegistry.hpp"
#include "core/config/Settings.hpp"
#include "core/config/exceptions/ConfigExceptions.hpp"
#include "render/vulkan/Registration.hpp"
#include "render/vulkan/rendering/World3DFormat.hpp"

namespace {
using aylo::render::vulkan::rendering::chooseSampleCount;
using Samples = vk::SampleCountFlagBits;

/// @brief Makes a Vulkan renderer, not started, whose `vulkan.msaa` is @p samples.
void createWith(double samples) {
    aylo::contract::renderer::RendererRegistry registry;
    aylo::render::vulkan::registerRenderer(registry);
    aylo::core::config::Settings settings;
    settings.set("renderer", "vulkan");
    settings.set("vulkan.msaa", samples);
    static_cast<void>(registry.create(settings));
}
}  // namespace

TEST(World3DFormat, DrawsWithTheSamplesAskedForWhenTheGpuCan) {
    const vk::SampleCountFlags all = Samples::e1 | Samples::e2 | Samples::e4 | Samples::e8;
    EXPECT_EQ(chooseSampleCount(1, all), Samples::e1);
    EXPECT_EQ(chooseSampleCount(2, all), Samples::e2);
    EXPECT_EQ(chooseSampleCount(4, all), Samples::e4);
}

TEST(World3DFormat, TakesTheNextLowerCountTheGpuCan) {
    EXPECT_EQ(chooseSampleCount(4, Samples::e1 | Samples::e2), Samples::e2);
    EXPECT_EQ(chooseSampleCount(2, Samples::e1 | Samples::e4), Samples::e1);  // never more than asked for
    EXPECT_EQ(chooseSampleCount(4, Samples::e1), Samples::e1);
    EXPECT_EQ(chooseSampleCount(0, Samples::e1 | Samples::e4), Samples::e1);
}

TEST(VulkanSettings, MsaaIsOneTwoOrFour) {
    for (const double samples : {1.0, 2.0, 4.0}) {
        EXPECT_NO_THROW(createWith(samples)) << samples;
    }
    for (const double samples : {0.0, 3.0, 8.0, 2.5}) {
        try {
            createWith(samples);
            FAIL() << samples;
        } catch (const aylo::core::config::exceptions::SettingsException& error) {
            EXPECT_NE(std::string{error.what()}.find("'vulkan.msaa' must be 1, 2 or 4"), std::string::npos)
                << error.what();
        }
    }
}
