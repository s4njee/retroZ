#include "video/VulkanPost.h"

#include "util/Png.h"
#include "video/Embedded.h"
#include "video/VulkanFilterCode.h"
#include "video/VulkanShaderContext.h"

#include <SDL3/SDL_render.h>
#include <SDL3/SDL_vulkan.h>
#include <snes_ntsc.h>

#include <array>
#include <cstring>
#include <span>
#include <vector>

namespace retroz::video {
namespace {

enum class Effect : std::uint32_t { Sai, Pattern, Resolve, Ntsc, Adjust, Count };
constexpr std::size_t kEffectCount = static_cast<std::size_t>(Effect::Count);
constexpr VkFormat kInputFormat = VK_FORMAT_B8G8R8A8_UNORM;
constexpr VkFormat kTargetFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkImageUsageFlags kSample = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
constexpr VkImageUsageFlags kOutput = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                      VK_IMAGE_USAGE_SAMPLED_BIT |
                                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
constexpr auto kFormatFeatures =
    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

struct Constants {
    int inputWidth, inputHeight, outputWidth, outputHeight;
    int scale, variant, phase, scanlines, grayscale, gamma;
};

int scanlineStrength(Scanlines strength) {
    switch (strength) {
    case Scanlines::None: return 0;
    case Scanlines::Full: return 100;
    case Scanlines::Quarter: return 25;
    case Scanlines::Half: return 50;
    }
    return 0;
}

template <typename T>
std::span<const std::uint8_t> raw(std::span<const T> values) {
    return {reinterpret_cast<const std::uint8_t*>(values.data()), values.size_bytes()};
}

} // namespace

struct VulkanPost::Impl {
    PFN_vkGetInstanceProcAddr entry = nullptr;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::uint32_t family = 0;
    VkPhysicalDeviceMemoryProperties memory{};

#define RETROZ_VULKAN_POST_FUNCTIONS(X)                                                            \
    X(vkGetDeviceQueue)                                                                            \
    X(vkQueueWaitIdle)                                                                             \
    X(vkQueueSubmit)                                                                               \
    X(vkCreateCommandPool)                                                                         \
    X(vkDestroyCommandPool)                                                                        \
    X(vkAllocateCommandBuffers)                                                                    \
    X(vkResetCommandPool)                                                                          \
    X(vkBeginCommandBuffer)                                                                        \
    X(vkEndCommandBuffer)                                                                          \
    X(vkCreateImage)                                                                               \
    X(vkDestroyImage)                                                                              \
    X(vkGetImageMemoryRequirements)                                                                \
    X(vkBindImageMemory)                                                                           \
    X(vkCreateImageView)                                                                           \
    X(vkDestroyImageView)                                                                          \
    X(vkCreateBuffer)                                                                              \
    X(vkDestroyBuffer)                                                                             \
    X(vkGetBufferMemoryRequirements)                                                               \
    X(vkBindBufferMemory)                                                                          \
    X(vkAllocateMemory)                                                                            \
    X(vkFreeMemory)                                                                                \
    X(vkMapMemory)                                                                                 \
    X(vkUnmapMemory)                                                                               \
    X(vkCmdPipelineBarrier)                                                                        \
    X(vkCmdCopyBufferToImage)                                                                      \
    X(vkCmdCopyImageToBuffer)                                                                      \
    X(vkCreateSampler)                                                                             \
    X(vkDestroySampler)                                                                            \
    X(vkCreateDescriptorSetLayout)                                                                 \
    X(vkDestroyDescriptorSetLayout)                                                                \
    X(vkCreateDescriptorPool)                                                                      \
    X(vkDestroyDescriptorPool)                                                                     \
    X(vkResetDescriptorPool)                                                                       \
    X(vkAllocateDescriptorSets)                                                                    \
    X(vkUpdateDescriptorSets)                                                                      \
    X(vkCreatePipelineLayout)                                                                      \
    X(vkDestroyPipelineLayout)                                                                     \
    X(vkCreateShaderModule)                                                                        \
    X(vkDestroyShaderModule)                                                                       \
    X(vkCreateComputePipelines)                                                                    \
    X(vkDestroyPipeline)                                                                           \
    X(vkCmdBindPipeline)                                                                           \
    X(vkCmdBindDescriptorSets)                                                                     \
    X(vkCmdPushConstants)                                                                          \
    X(vkCmdDispatch)

#define DECLARE(name) PFN_##name name = nullptr;
    RETROZ_VULKAN_POST_FUNCTIONS(DECLARE)
#undef DECLARE

    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
        unsigned width = 0, height = 0;
    };
    struct Buffer {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        std::uint8_t* map = nullptr;
        VkDeviceSize size = 0;
    };
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commands = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptors = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    std::array<VkPipeline, kEffectCount> pipelines{};
    Image input, shaderInput, shaderOutput;
    VulkanShaderContext shaderContext;
    std::array<Image, 3> passes{};
    std::array<Image, 4> tables{};
    std::array<bool, 4> tableReady{};
    Buffer hostInput, tableInput, hostOutput;

    ~Impl();
    bool start(SDL_Renderer* renderer);
    bool begin();
    void discardCommands();
    Frame filter(const Frame& frame, const FilterOptions& options, std::uint64_t phase);
    bool finish();
    bool fit(Image& image, unsigned w, unsigned h, VkFormat format, VkImageUsageFlags usage);
    bool fit(Buffer& buffer, VkDeviceSize size, VkBufferUsageFlags usage);
    void free(Image& image);
    void free(Buffer& buffer);
    std::uint32_t memoryType(std::uint32_t bits, VkMemoryPropertyFlags flags) const;
    void transition(Image& image, VkImageLayout layout) const;
    bool upload(Image& image, Buffer& staging, std::span<const std::uint8_t> data);
    Frame download(Image& image);
    bool dispatch(Effect effect, Image& from, Image& to, const Constants& values,
                  Image* pattern = nullptr, Image* table = nullptr);
    Image* lookup(unsigned index);
};

bool VulkanPost::Impl::start(SDL_Renderer* renderer) {
    const auto props = SDL_GetRendererProperties(renderer);
    instance = static_cast<VkInstance>(
        SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_INSTANCE_POINTER, nullptr));
    gpu = static_cast<VkPhysicalDevice>(
        SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_PHYSICAL_DEVICE_POINTER, nullptr));
    device = static_cast<VkDevice>(
        SDL_GetPointerProperty(props, SDL_PROP_RENDERER_VULKAN_DEVICE_POINTER, nullptr));
    entry = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    const auto familyIndex = SDL_GetNumberProperty(
        props, SDL_PROP_RENDERER_VULKAN_GRAPHICS_QUEUE_FAMILY_INDEX_NUMBER, -1);
    if (!instance || !gpu || !device || !entry || familyIndex < 0) return false;
    family = static_cast<std::uint32_t>(familyIndex);
    const auto deviceProc =
        reinterpret_cast<PFN_vkGetDeviceProcAddr>(entry(instance, "vkGetDeviceProcAddr"));
    const auto getMemory = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
        entry(instance, "vkGetPhysicalDeviceMemoryProperties"));
    if (!deviceProc || !getMemory) return false;
    getMemory(gpu, &memory);
#define LOAD(name)                                                                                 \
    name = reinterpret_cast<PFN_##name>(deviceProc(device, #name));                                \
    if (!name) return false;
    RETROZ_VULKAN_POST_FUNCTIONS(LOAD)
#undef LOAD
#undef RETROZ_VULKAN_POST_FUNCTIONS

    vkGetDeviceQueue(device, family, 0, &queue);
    shaderContext.device = {gpu, instance, device, queue, entry};
    VkCommandPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool.queueFamilyIndex = family;
    if (vkCreateCommandPool(device, &pool, nullptr, &commandPool) != VK_SUCCESS) return false;
    VkCommandBufferAllocateInfo command{};
    command.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    command.commandPool = commandPool;
    command.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    command.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device, &command, &commands) != VK_SUCCESS) return false;

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = samplerInfo.minFilter = VK_FILTER_NEAREST;
    samplerInfo.addressModeU = samplerInfo.addressModeV = samplerInfo.addressModeW =
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(device, &samplerInfo, nullptr, &sampler) != VK_SUCCESS) return false;

    std::array<VkDescriptorSetLayoutBinding, 4> bindings{};
    for (std::uint32_t i = 0; i < bindings.size(); ++i) {
        bindings[i] = {i,
                       i == 3 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                              : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                       1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    }
    VkDescriptorSetLayoutCreateInfo descriptorInfo{};
    descriptorInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    descriptorInfo.bindingCount = static_cast<std::uint32_t>(bindings.size());
    descriptorInfo.pBindings = bindings.data();
    if (vkCreateDescriptorSetLayout(device, &descriptorInfo, nullptr, &descriptors) != VK_SUCCESS) {
        return false;
    }
    const std::array sizes{VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 9},
                           VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 3}};
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 3;
    poolInfo.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
    poolInfo.pPoolSizes = sizes.data();
    if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS)
        return false;
    const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Constants)};
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &descriptors;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &range;
    return vkCreatePipelineLayout(device, &layout, nullptr, &pipelineLayout) == VK_SUCCESS;
}

VulkanPost::Impl::~Impl() {
    if (queue && vkQueueWaitIdle) vkQueueWaitIdle(queue);
    for (auto& image : tables) free(image);
    for (auto& image : passes) free(image);
    free(input);
    free(shaderInput);
    free(shaderOutput);
    free(hostInput);
    free(hostOutput);
    free(tableInput);
    for (auto pipeline : pipelines)
        if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
    if (pipelineLayout) vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
    if (descriptorPool) vkDestroyDescriptorPool(device, descriptorPool, nullptr);
    if (descriptors) vkDestroyDescriptorSetLayout(device, descriptors, nullptr);
    if (sampler) vkDestroySampler(device, sampler, nullptr);
    if (commandPool) vkDestroyCommandPool(device, commandPool, nullptr);
}

bool VulkanPost::Impl::begin() {
    if (vkResetCommandPool(device, commandPool, 0) != VK_SUCCESS ||
        vkResetDescriptorPool(device, descriptorPool, 0) != VK_SUCCESS)
        return false;
    VkCommandBufferBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    return vkBeginCommandBuffer(commands, &info) == VK_SUCCESS;
}

void VulkanPost::Impl::discardCommands() {
    vkQueueWaitIdle(queue);
    vkResetCommandPool(device, commandPool, 0);
    free(input);
    free(shaderInput);
    free(shaderOutput);
    for (auto& image : passes) free(image);
    for (auto& image : tables) free(image);
    tableReady.fill(false);
}

bool VulkanPost::Impl::finish() {
    if (vkEndCommandBuffer(commands) != VK_SUCCESS) return false;
    VkSubmitInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    info.commandBufferCount = 1;
    info.pCommandBuffers = &commands;
    return vkQueueSubmit(queue, 1, &info, VK_NULL_HANDLE) == VK_SUCCESS &&
           vkQueueWaitIdle(queue) == VK_SUCCESS;
}

std::uint32_t VulkanPost::Impl::memoryType(std::uint32_t bits, VkMemoryPropertyFlags flags) const {
    for (std::uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) != 0 && (memory.memoryTypes[i].propertyFlags & flags) == flags)
            return i;
    }
    return VK_MAX_MEMORY_TYPES;
}

void VulkanPost::Impl::free(Image& image) {
    if (image.view) vkDestroyImageView(device, image.view, nullptr);
    if (image.image) vkDestroyImage(device, image.image, nullptr);
    if (image.memory) vkFreeMemory(device, image.memory, nullptr);
    image = {};
}

void VulkanPost::Impl::free(Buffer& buffer) {
    if (buffer.map) vkUnmapMemory(device, buffer.memory);
    if (buffer.buffer) vkDestroyBuffer(device, buffer.buffer, nullptr);
    if (buffer.memory) vkFreeMemory(device, buffer.memory, nullptr);
    buffer = {};
}

bool VulkanPost::Impl::fit(Image& image, unsigned w, unsigned h, VkFormat format,
                           VkImageUsageFlags usage) {
    if (image.view && image.width == w && image.height == h) return true;
    free(image);
    VkImageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {w, h, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = usage;
    if (vkCreateImage(device, &info, nullptr, &image.image) != VK_SUCCESS) return false;
    VkMemoryRequirements wanted{};
    vkGetImageMemoryRequirements(device, image.image, &wanted);
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = wanted.size;
    alloc.memoryTypeIndex = memoryType(wanted.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (alloc.memoryTypeIndex == VK_MAX_MEMORY_TYPES ||
        vkAllocateMemory(device, &alloc, nullptr, &image.memory) != VK_SUCCESS ||
        vkBindImageMemory(device, image.image, image.memory, 0) != VK_SUCCESS)
        return false;
    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = image.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    image.width = w;
    image.height = h;
    return vkCreateImageView(device, &view, nullptr, &image.view) == VK_SUCCESS;
}

bool VulkanPost::Impl::fit(Buffer& buffer, VkDeviceSize size, VkBufferUsageFlags usage) {
    if (buffer.map && size <= buffer.size) return true;
    free(buffer);
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size;
    info.usage = usage;
    if (vkCreateBuffer(device, &info, nullptr, &buffer.buffer) != VK_SUCCESS) return false;
    VkMemoryRequirements wanted{};
    vkGetBufferMemoryRequirements(device, buffer.buffer, &wanted);
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = wanted.size;
    alloc.memoryTypeIndex = memoryType(wanted.memoryTypeBits, kFormatFeatures);
    void* mapped = nullptr;
    if (alloc.memoryTypeIndex == VK_MAX_MEMORY_TYPES ||
        vkAllocateMemory(device, &alloc, nullptr, &buffer.memory) != VK_SUCCESS ||
        vkBindBufferMemory(device, buffer.buffer, buffer.memory, 0) != VK_SUCCESS ||
        vkMapMemory(device, buffer.memory, 0, size, 0, &mapped) != VK_SUCCESS)
        return false;
    buffer.map = static_cast<std::uint8_t*>(mapped);
    buffer.size = size;
    return true;
}

void VulkanPost::Impl::transition(Image& image, VkImageLayout layout) const {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    constexpr auto access = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    barrier.srcAccessMask = image.layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0u : access;
    barrier.dstAccessMask = access;
    barrier.oldLayout = image.layout;
    barrier.newLayout = layout;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image.image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                         &barrier);
    image.layout = layout;
}

bool VulkanPost::Impl::upload(Image& image, Buffer& staging, std::span<const std::uint8_t> data) {
    if (!fit(staging, data.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) return false;
    std::memcpy(staging.map, data.data(), data.size());
    transition(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {image.width, image.height, 1};
    vkCmdCopyBufferToImage(commands, staging.buffer, image.image, image.layout, 1, &copy);
    transition(image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return true;
}

Frame VulkanPost::Impl::download(Image& image) {
    const auto count = std::size_t{image.width} * image.height;
    if (!fit(hostOutput, count * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT)) return {};
    transition(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {image.width, image.height, 1};
    vkCmdCopyImageToBuffer(commands, image.image, image.layout, hostOutput.buffer, 1, &copy);
    if (!finish()) return {};
    Frame frame{image.width, image.height, {}};
    frame.pixels.resize(count);
    for (std::size_t p = 0; p < count; ++p) {
        const auto* rgba = hostOutput.map + p * 4;
        frame.pixels[p] = (std::uint32_t{rgba[3]} << 24u) | (std::uint32_t{rgba[0]} << 16u) |
                          (std::uint32_t{rgba[1]} << 8u) | rgba[2];
    }
    return frame;
}

bool VulkanPost::Impl::dispatch(Effect effect, Image& from, Image& to, const Constants& values,
                                Image* pattern, Image* table) {
    const auto i = static_cast<std::size_t>(effect);
    auto& pipeline = pipelines[i];
    if (!pipeline) {
        using namespace vulkanFilters;
        static constexpr std::array<std::span<const std::uint32_t>, kEffectCount> code{
            sai, hqPattern, hqResolve, ntsc, adjust};
        VkShaderModuleCreateInfo moduleInfo{};
        moduleInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        moduleInfo.codeSize = code[i].size_bytes();
        moduleInfo.pCode = code[i].data();
        VkShaderModule module = VK_NULL_HANDLE;
        if (vkCreateShaderModule(device, &moduleInfo, nullptr, &module) != VK_SUCCESS) return false;
        VkComputePipelineCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        info.stage.module = module;
        info.stage.pName = "main";
        info.layout = pipelineLayout;
        const auto result =
            vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
        vkDestroyShaderModule(device, module, nullptr);
        if (result != VK_SUCCESS) return false;
    }
    if (!fit(to, static_cast<unsigned>(values.outputWidth),
             static_cast<unsigned>(values.outputHeight), kTargetFormat, kOutput))
        return false;
    transition(to, VK_IMAGE_LAYOUT_GENERAL);
    VkDescriptorSetAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc.descriptorPool = descriptorPool;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &descriptors;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(device, &alloc, &set) != VK_SUCCESS) return false;
    const std::array images{
        VkDescriptorImageInfo{sampler, from.view, from.layout},
        VkDescriptorImageInfo{sampler, pattern ? pattern->view : from.view, from.layout},
        VkDescriptorImageInfo{sampler, table ? table->view : from.view, from.layout},
        VkDescriptorImageInfo{VK_NULL_HANDLE, to.view, to.layout}};
    std::array<VkWriteDescriptorSet, 4> writes{};
    for (std::uint32_t binding = 0; binding < writes.size(); ++binding) {
        writes[binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[binding].dstSet = set;
        writes[binding].dstBinding = binding;
        writes[binding].descriptorCount = 1;
        writes[binding].descriptorType = binding == 3 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                                      : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[binding].pImageInfo = &images[binding];
    }
    vkUpdateDescriptorSets(device, static_cast<std::uint32_t>(writes.size()), writes.data(), 0,
                           nullptr);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &set, 0,
                            nullptr);
    vkCmdPushConstants(commands, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(values),
                       &values);
    vkCmdDispatch(commands, (to.width + 7) / 8, (to.height + 7) / 8, 1);
    transition(to, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return true;
}

VulkanPost::Impl::Image* VulkanPost::Impl::lookup(unsigned index) {
    if (tableReady[index]) return &tables[index];
    auto& image = tables[index];
    if (index == 3) {
        constexpr unsigned size = 1024;
        const auto ntsc = std::make_unique<snes_ntsc_t>();
        snes_ntsc_init(ntsc.get(), &snes_ntsc_composite);
        std::vector<std::uint32_t> taps;
        taps.reserve(std::size_t{size} * size);
        for (const auto& row : ntsc->table) {
            for (const auto tap : row) taps.push_back(static_cast<std::uint32_t>(tap));
        }
        if (!fit(image, size, size, VK_FORMAT_R32_UINT, kSample) ||
            !upload(image, tableInput, raw(std::span<const std::uint32_t>(taps))))
            return nullptr;
    } else {
        constexpr std::array<std::span<const std::uint8_t>, 3> images{shaders::hq2, shaders::hq3,
                                                                      shaders::hq4};
        const auto frame = png::decode(images[index], nullptr, true);
        if (!frame || !fit(image, frame->width, frame->height, kInputFormat, kSample) ||
            !upload(image, tableInput, raw(std::span<const std::uint32_t>(frame->pixels))))
            return nullptr;
    }
    return &image;
}

VulkanPost::VulkanPost(SDL_Renderer* renderer) : impl_(std::make_unique<Impl>()) {
    if (!impl_->start(renderer)) impl_.reset();
}
VulkanPost::~VulkanPost() = default;
bool VulkanPost::ok() const { return static_cast<bool>(impl_); }

const VulkanShaderContext* VulkanPost::shaderContext() const {
    return impl_ ? &impl_->shaderContext : nullptr;
}

Frame VulkanPost::shader(const Frame& frame, unsigned width, unsigned height,
                         const VulkanShaderContext& context) {
    if (!impl_ || !context.record || frame.pixels.empty() || width == 0 || height == 0) return {};
    auto& impl = *impl_;
    auto& input = impl.shaderInput;
    auto& output = impl.shaderOutput;
    if (impl.begin() &&
        impl.fit(input, frame.width, frame.height, kInputFormat,
                 kSample | VK_IMAGE_USAGE_TRANSFER_SRC_BIT) &&
        impl.fit(output, width, height, kTargetFormat, kOutput) &&
        impl.upload(input, impl.hostInput, raw(std::span<const std::uint32_t>(frame.pixels)))) {
        impl.transition(output, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        if (impl.finish() && impl.begin() &&
            context.record(impl.commands, {input.image, kInputFormat, input.width, input.height},
                           {output.image, kTargetFormat, width, height})) {
            auto rendered = impl.download(output);
            if (!rendered.pixels.empty()) return rendered;
        }
    }
    impl.discardCommands();
    return {};
}

Frame VulkanPost::filter(const Frame& frame, const FilterOptions& options, std::uint64_t phase) {
    if (!impl_ || frame.pixels.empty() || options == FilterOptions{}) return {};
    auto result = impl_->filter(frame, options, phase);
    if (result.pixels.empty()) impl_->discardCommands();
    return result;
}

Frame VulkanPost::Impl::filter(const Frame& frame, const FilterOptions& options,
                               std::uint64_t phase) {
    if (!begin()) return {};
    auto& impl = *this;
    if (!impl.fit(impl.input, frame.width, frame.height, kInputFormat, kSample) ||
        !impl.upload(impl.input, impl.hostInput, raw(std::span<const std::uint32_t>(frame.pixels))))
        return {};
    auto* current = &impl.input;
    std::size_t next = 0;
    const int variant = static_cast<int>(options.filter) - static_cast<int>(Filter::Sai);
    const auto pass = [&](Effect effect, int width, int height, int scale,
                          Impl::Image* pattern = nullptr, Impl::Image* table = nullptr) {
        auto& target = impl.passes[next++];
        const Constants values{static_cast<int>(current->width),
                               static_cast<int>(current->height),
                               width,
                               height,
                               scale,
                               variant,
                               static_cast<int>(phase & 1u),
                               scanlineStrength(options.scanlines),
                               options.grayscale,
                               options.gamma};
        if (!impl.dispatch(effect, *current, target, values, pattern, table)) return false;
        current = &target;
        return true;
    };
    const int width = static_cast<int>(frame.width);
    const int height = static_cast<int>(frame.height);
    int usedTable = -1;
    switch (options.filter) {
    case Filter::None: break;
    case Filter::Sai:
    case Filter::SuperEagle:
    case Filter::SuperSai:
        if (!pass(Effect::Sai, width * 2, height * 2, 2)) return {};
        break;
    case Filter::Hq2x:
    case Filter::Hq3x:
    case Filter::Hq4x: {
        const int index = static_cast<int>(options.filter) - static_cast<int>(Filter::Hq2x);
        const int scale = index + 2;
        auto* table = impl.lookup(static_cast<unsigned>(index));
        if (!table || !pass(Effect::Pattern, width, height, 1)) return {};
        auto* pattern = current;
        current = &impl.input;
        if (!pass(Effect::Resolve, width * scale, height * scale, scale, pattern, table)) return {};
        usedTable = index;
        break;
    }
    case Filter::Ntsc: {
        auto* table = impl.lookup(3);
        if (!table ||
            !pass(Effect::Ntsc, ((width + 1) / 3 + 1) * 7, height * 2, 2, nullptr, table)) {
            return {};
        }
        usedTable = 3;
        break;
    }
    }
    if (options.scanlines != Scanlines::None || options.grayscale || options.gamma != 0) {
        const int scale = options.scanlines != Scanlines::None ? 2 : 1;
        if (!pass(Effect::Adjust, static_cast<int>(current->width),
                  static_cast<int>(current->height) * scale, scale))
            return {};
    }
    auto result = impl.download(*current);
    if (!result.pixels.empty() && usedTable >= 0) {
        impl.tableReady[static_cast<std::size_t>(usedTable)] = true;
    }
    return result;
}

} // namespace retroz::video
