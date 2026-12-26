/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** World3DFormat
*/

#include "World3DFormat.hpp"

#include <cstdint>
#include <vulkan/vulkan.hpp>

namespace aylo::render::vulkan::rendering {

vk::SampleCountFlagBits chooseSampleCount(std::uint32_t wanted, vk::SampleCountFlags supported) noexcept {
    if (wanted >= 4 && (supported & vk::SampleCountFlagBits::e4)) {
        return vk::SampleCountFlagBits::e4;
    }
    if (wanted >= 2 && (supported & vk::SampleCountFlagBits::e2)) {
        return vk::SampleCountFlagBits::e2;
    }
    return vk::SampleCountFlagBits::e1;
}

}  // namespace aylo::render::vulkan::rendering
