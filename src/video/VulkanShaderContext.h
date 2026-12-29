#pragma once

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#define LIBRA_RUNTIME_VULKAN
#include <librashader.h>

#include <functional>

namespace retroz::video {

struct VulkanShaderContext {
    libra_device_vk_t device{};
    std::function<bool(VkCommandBuffer, libra_image_vk_t, libra_image_vk_t)> record;
};

} // namespace retroz::video
