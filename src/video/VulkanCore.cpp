#include "video/VulkanCore.h"

#include "platform/Platform.h"
#include "platform/SharedSurface.h"
#include "util/Log.h"

#include <SDL3/SDL_loadso.h>
#include <glad/gl.h>

#define VK_NO_PROTOTYPES
#include <libretro_vulkan.h>
#include <vulkan/vulkan_metal.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <mutex>
#include <vector>

namespace retroz::video {
namespace {

// How many frames the core may have under way. It waits for one's copy before reusing it.
constexpr std::uint32_t kFrames = 3;
constexpr std::uint64_t kForever = ~std::uint64_t{0};

PFN_vkGetInstanceProcAddr loadVulkan() {
    for (const auto& path : platform::vulkanLibraries()) {
        const auto name = platform::pathToUtf8(path);
        SDL_SharedObject* library = SDL_LoadObject(name.c_str()); // kept until retroZ quits
        if (!library) continue;
        if (auto* load = SDL_LoadFunction(library, "vkGetInstanceProcAddr")) {
            log::info("Vulkan: {}", name);
            return reinterpret_cast<PFN_vkGetInstanceProcAddr>(load);
        }
        SDL_UnloadObject(library);
    }
    return nullptr;
}

PFN_vkGetInstanceProcAddr getInstanceProcAddr() {
    static const PFN_vkGetInstanceProcAddr loaded = loadVulkan();
    return loaded;
}

void addUnique(std::vector<const char*>& names, const char* name) {
    if (std::ranges::none_of(names, [&](const char* n) { return std::strcmp(n, name) == 0; })) {
        names.push_back(name);
    }
}

} // namespace

struct VulkanCore::Impl {
#define RETROZ_VK_INSTANCE(X)                                                                      \
    X(vkDestroyInstance)                                                                           \
    X(vkEnumeratePhysicalDevices)                                                                  \
    X(vkGetPhysicalDeviceMemoryProperties)                                                         \
    X(vkGetPhysicalDeviceProperties)                                                               \
    X(vkEnumerateDeviceExtensionProperties)                                                        \
    X(vkCreateDevice)                                                                              \
    X(vkGetDeviceProcAddr)                                                                         \
    X(vkDestroySurfaceKHR)
#define RETROZ_VK_DEVICE(X)                                                                        \
    X(vkDestroyDevice)                                                                             \
    X(vkDeviceWaitIdle)                                                                            \
    X(vkCreateImage)                                                                               \
    X(vkDestroyImage)                                                                              \
    X(vkGetImageMemoryRequirements)                                                                \
    X(vkAllocateMemory)                                                                            \
    X(vkFreeMemory)                                                                                \
    X(vkCreateBuffer)                                                                              \
    X(vkDestroyBuffer)                                                                             \
    X(vkGetBufferMemoryRequirements)                                                               \
    X(vkBindBufferMemory)                                                                          \
    X(vkMapMemory)                                                                                 \
    X(vkUnmapMemory)                                                                               \
    X(vkCmdCopyImageToBuffer)                                                                      \
    X(vkBindImageMemory)                                                                           \
    X(vkCreateCommandPool)                                                                         \
    X(vkDestroyCommandPool)                                                                        \
    X(vkAllocateCommandBuffers)                                                                    \
    X(vkBeginCommandBuffer)                                                                        \
    X(vkEndCommandBuffer)                                                                          \
    X(vkCmdPipelineBarrier)                                                                        \
    X(vkCmdBlitImage)                                                                              \
    X(vkCreateFence)                                                                               \
    X(vkDestroyFence)                                                                              \
    X(vkResetFences)                                                                               \
    X(vkWaitForFences)                                                                             \
    X(vkQueueSubmit)
#define RETROZ_VK_MEMBER(name) PFN_##name name = nullptr;
    RETROZ_VK_INSTANCE(RETROZ_VK_MEMBER)
    RETROZ_VK_DEVICE(RETROZ_VK_MEMBER)
#undef RETROZ_VK_MEMBER

    // One frame's copy: the surface it goes to, and what makes it.
    struct Slot {
        std::unique_ptr<platform::SharedSurface> surface;
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkBuffer staging = VK_NULL_HANDLE;
        VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
        void* pixels = nullptr;
        VkCommandBuffer commands = VK_NULL_HANDLE;
        VkFence done = VK_NULL_HANDLE;
        bool pending = false; // sent to the GPU and not waited for yet
        unsigned width = 0, height = 0;
        // In retroZ's OpenGL context.
        unsigned texture = 0;
        bool attached = false;
        bool uploaded = false;
    };

    const bool shareSurface = platform::SharedSurface::available();
    VkPhysicalDeviceMemoryProperties memory{};
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR windowless = VK_NULL_HANDLE; // the surface cores expect; nothing shows it
    retro_vulkan_context context{};
    VkCommandPool pool = VK_NULL_HANDLE;
    void* metalQueue = nullptr;
    std::string deviceName;
    retro_hw_render_interface_vulkan interface{};

    std::mutex queueMutex; // lock_queue: the core and retroZ share the queue
    std::mutex mutex;      // everything below
    std::array<Slot, kFrames> slots;
    std::uint32_t index = 0; // the slot of the frame the core is making (its "sync index")
    int newest = -1;         // the slot of the last frame presented
    std::vector<unsigned> oldTextures; // of surfaces replaced, to delete with OpenGL current

    // What the core said about the frame it is about to present.
    retro_vulkan_image image{};
    bool imageSet = false;
    std::vector<VkSemaphore> waitFor;
    std::vector<VkCommandBuffer> coreCommands;
    VkSemaphore signal = VK_NULL_HANDLE;

    ~Impl();
    bool createInstance(const retro_hw_render_context_negotiation_interface_vulkan& core,
                        std::string& error);
    bool createDevice(const retro_hw_render_context_negotiation_interface_vulkan& core,
                      std::string& error);
    bool createSlots(std::string& error);
    bool fit(Slot& slot, unsigned width, unsigned height);
    bool stage(Slot& slot, unsigned width, unsigned height);
    std::uint32_t memoryType(std::uint32_t bits, VkMemoryPropertyFlags flags) const;
    void releaseImage(Slot& slot);
    void finish(Slot& slot);
    void record(const Slot& slot, unsigned width, unsigned height) const;
    void fillInterface();

    static VkInstance instanceWrapper(void* opaque, const VkInstanceCreateInfo* info);
    static VkDevice deviceWrapper(VkPhysicalDevice gpu, void* opaque,
                                  const VkDeviceCreateInfo* info);
    // What sharing needs from the device, of the extensions this one has.
    std::vector<const char*> deviceExtensions(VkPhysicalDevice gpu) const;
    bool makeDevice(const retro_hw_render_context_negotiation_interface_vulkan& core);
};

namespace {

template <typename Fn>
Fn instanceFunction(VkInstance instance, const char* name) {
    return reinterpret_cast<Fn>(getInstanceProcAddr()(instance, name));
}

} // namespace

// The core makes the instance through this, so retroZ can add what it needs itself.
VkInstance VulkanCore::Impl::instanceWrapper(void* opaque, const VkInstanceCreateInfo* info) {
    const auto& self = *static_cast<Impl*>(opaque);
    VkInstanceCreateInfo mine = *info;
    // Dolphin asks for Vulkan 1.0 and then needs functions from 1.1.
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    if (info->pApplicationInfo) app = *info->pApplicationInfo;
    app.apiVersion = std::max(app.apiVersion, VK_API_VERSION_1_1);
    mine.pApplicationInfo = &app;
    std::vector<const char*> extensions(
        info->ppEnabledExtensionNames, info->ppEnabledExtensionNames + info->enabledExtensionCount);
    addUnique(extensions, VK_KHR_SURFACE_EXTENSION_NAME);
    if (self.shareSurface) addUnique(extensions, VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME);
    mine.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
    mine.ppEnabledExtensionNames = extensions.data();
    // Lets picture() ask for the Metal queue.
    VkExportMetalObjectCreateInfoEXT exports{
        VK_STRUCTURE_TYPE_EXPORT_METAL_OBJECT_CREATE_INFO_EXT, info->pNext,
        VK_EXPORT_METAL_OBJECT_TYPE_METAL_COMMAND_QUEUE_BIT_EXT};
    if (self.shareSurface) mine.pNext = &exports;
    const auto create = instanceFunction<PFN_vkCreateInstance>(nullptr, "vkCreateInstance");
    VkInstance instance = VK_NULL_HANDLE;
    const VkResult result = create ? create(&mine, nullptr, &instance) : VK_ERROR_UNKNOWN;
    if (result != VK_SUCCESS) {
        log::error("vkCreateInstance failed ({})", static_cast<int>(result));
        return VK_NULL_HANDLE;
    }
    return instance;
}

std::vector<const char*> VulkanCore::Impl::deviceExtensions(VkPhysicalDevice gpu) const {
    std::uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> offered(count);
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, offered.data());
    std::vector<const char*> names{VK_EXT_METAL_OBJECTS_EXTENSION_NAME,
                                   "VK_KHR_portability_subset"};
    std::erase_if(names, [&](const char* name) {
        return std::ranges::none_of(
            offered, [&](const auto& e) { return std::strcmp(e.extensionName, name) == 0; });
    });
    return names;
}

VkDevice VulkanCore::Impl::deviceWrapper(VkPhysicalDevice gpu, void* opaque,
                                         const VkDeviceCreateInfo* info) {
    auto& self = *static_cast<Impl*>(opaque);
    VkDeviceCreateInfo mine = *info;
    std::vector<const char*> extensions(
        info->ppEnabledExtensionNames, info->ppEnabledExtensionNames + info->enabledExtensionCount);
    for (const char* name : self.deviceExtensions(gpu)) addUnique(extensions, name);
    mine.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
    mine.ppEnabledExtensionNames = extensions.data();
    VkDevice device = VK_NULL_HANDLE;
    const VkResult result = self.vkCreateDevice(gpu, &mine, nullptr, &device);
    if (result != VK_SUCCESS) {
        log::error("vkCreateDevice failed ({})", static_cast<int>(result));
        return VK_NULL_HANDLE;
    }
    return device;
}

bool VulkanCore::Impl::createInstance(
    const retro_hw_render_context_negotiation_interface_vulkan& core, std::string& error) {
    static constexpr VkApplicationInfo kDefault{VK_STRUCTURE_TYPE_APPLICATION_INFO,
                                                nullptr,
                                                "retroZ",
                                                0,
                                                "libretro",
                                                0,
                                                VK_API_VERSION_1_1};
    const VkApplicationInfo* app =
        core.get_application_info ? core.get_application_info() : nullptr;
    if (!app) app = &kDefault;
    if (core.interface_version >= 2 && core.create_instance) {
        instance = core.create_instance(getInstanceProcAddr(), app, &Impl::instanceWrapper, this);
    } else {
        VkInstanceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        info.pApplicationInfo = app;
        instance = instanceWrapper(this, &info);
    }
    if (!instance) {
        error = "Vulkan could not be started";
        return false;
    }
    bool complete = true;
#define RETROZ_VK_LOAD(name)                                                                       \
    name = instanceFunction<PFN_##name>(instance, #name);                                          \
    complete = complete && name != nullptr;
    RETROZ_VK_INSTANCE(RETROZ_VK_LOAD)
#undef RETROZ_VK_LOAD
    if (!complete) {
        error = "this Vulkan loader is too old";
        return false;
    }
    if (shareSurface) {
        const auto createSurface = instanceFunction<PFN_vkCreateHeadlessSurfaceEXT>(
            instance, "vkCreateHeadlessSurfaceEXT");
        const VkHeadlessSurfaceCreateInfoEXT info{
            VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT, nullptr, 0};
        if (!createSurface || createSurface(instance, &info, nullptr, &windowless) != VK_SUCCESS) {
            error = "MoltenVK could not create a headless surface";
            return false;
        }
    }
    return true;
}

bool VulkanCore::Impl::makeDevice(
    const retro_hw_render_context_negotiation_interface_vulkan& core) {
    if (core.interface_version >= 2 && core.create_device2) {
        return core.create_device2(&context, instance, VK_NULL_HANDLE, windowless,
                                   getInstanceProcAddr(), &Impl::deviceWrapper, this);
    }
    // Version 1, which Cemu uses: the core makes the device by itself and is told what to add.
    std::uint32_t count = 1;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    if (vkEnumeratePhysicalDevices(instance, &count, &gpu) < 0 || count == 0) return false;
    auto extensions = deviceExtensions(gpu);
    const VkPhysicalDeviceFeatures features{};
    return core.create_device(&context, instance, gpu, windowless, getInstanceProcAddr(),
                              extensions.data(), static_cast<unsigned>(extensions.size()), nullptr,
                              0, &features);
}

bool VulkanCore::Impl::createDevice(
    const retro_hw_render_context_negotiation_interface_vulkan& core, std::string& error) {
    if (!makeDevice(core) || !context.device) {
        error = "no graphics device suits the core's Vulkan renderer";
        return false;
    }
    bool complete = true;
#define RETROZ_VK_LOAD(name)                                                                       \
    name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(context.device, #name));               \
    complete = complete && name != nullptr;
    RETROZ_VK_DEVICE(RETROZ_VK_LOAD)
#undef RETROZ_VK_LOAD
    if (!complete) {
        error = "this Vulkan can't share its pictures with OpenGL";
        return false;
    }
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(context.gpu, &properties);
    deviceName = properties.deviceName;

    vkGetPhysicalDeviceMemoryProperties(context.gpu, &memory);
    if (shareSurface) {
        const auto exportObjects = reinterpret_cast<PFN_vkExportMetalObjectsEXT>(
            vkGetDeviceProcAddr(context.device, "vkExportMetalObjectsEXT"));
        if (!exportObjects) {
            error = "MoltenVK cannot export Metal objects";
            return false;
        }
        VkExportMetalCommandQueueInfoEXT queue{
            VK_STRUCTURE_TYPE_EXPORT_METAL_COMMAND_QUEUE_INFO_EXT, nullptr, context.queue, nullptr};
        VkExportMetalObjectsInfoEXT objects{VK_STRUCTURE_TYPE_EXPORT_METAL_OBJECTS_INFO_EXT,
                                            &queue};
        exportObjects(context.device, &objects);
        metalQueue = static_cast<void*>(queue.mtlCommandQueue);
    }
    return true;
}

bool VulkanCore::Impl::createSlots(std::string& error) {
    const VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                           VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                                           context.queue_family_index};
    bool ok = vkCreateCommandPool(context.device, &poolInfo, nullptr, &pool) == VK_SUCCESS;
    for (auto& slot : slots) {
        if (!ok) break;
        const VkCommandBufferAllocateInfo buffer{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                                 nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        const VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
        ok = vkAllocateCommandBuffers(context.device, &buffer, &slot.commands) == VK_SUCCESS &&
             vkCreateFence(context.device, &fence, nullptr, &slot.done) == VK_SUCCESS;
    }
    if (!ok) error = "Vulkan ran out of memory";
    return ok;
}

void VulkanCore::Impl::finish(Slot& slot) {
    if (!slot.pending) return;
    vkWaitForFences(context.device, 1, &slot.done, VK_TRUE, kForever);
    slot.pending = false;
}

void VulkanCore::Impl::releaseImage(Slot& slot) {
    if (slot.pixels) vkUnmapMemory(context.device, slot.stagingMemory);
    if (slot.staging) vkDestroyBuffer(context.device, slot.staging, nullptr);
    if (slot.stagingMemory) vkFreeMemory(context.device, slot.stagingMemory, nullptr);
    slot.pixels = nullptr;
    slot.staging = VK_NULL_HANDLE;
    slot.stagingMemory = VK_NULL_HANDLE;
    slot.uploaded = false;
    if (slot.image) vkDestroyImage(context.device, slot.image, nullptr);
    if (slot.memory) vkFreeMemory(context.device, slot.memory, nullptr);
    slot.image = VK_NULL_HANDLE;
    slot.memory = VK_NULL_HANDLE;
    if (slot.texture) oldTextures.push_back(slot.texture);
    slot.texture = 0;
    slot.attached = false;
    slot.surface.reset();
}

std::uint32_t VulkanCore::Impl::memoryType(std::uint32_t bits, VkMemoryPropertyFlags flags) const {
    for (std::uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags) return i;
    }
    return VK_MAX_MEMORY_TYPES;
}

bool VulkanCore::Impl::stage(Slot& slot, unsigned width, unsigned height) {
    VkBufferCreateInfo buffer{};
    buffer.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer.size = VkDeviceSize{width} * height * 4;
    buffer.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkCreateBuffer(context.device, &buffer, nullptr, &slot.staging) != VK_SUCCESS) return false;
    VkMemoryRequirements wanted{};
    vkGetBufferMemoryRequirements(context.device, slot.staging, &wanted);
    const auto type = memoryType(wanted.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    const VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, wanted.size,
                                    type};
    return type != VK_MAX_MEMORY_TYPES &&
           vkAllocateMemory(context.device, &info, nullptr, &slot.stagingMemory) == VK_SUCCESS &&
           vkBindBufferMemory(context.device, slot.staging, slot.stagingMemory, 0) == VK_SUCCESS &&
           vkMapMemory(context.device, slot.stagingMemory, 0, buffer.size, 0, &slot.pixels) ==
               VK_SUCCESS;
}

// Convert core images to BGRA in either an IOSurface or a host-visible staging buffer.
bool VulkanCore::Impl::fit(Slot& slot, unsigned width, unsigned height) {
    if (slot.image && slot.width == width && slot.height == height) return true;
    releaseImage(slot);
    VkImportMetalIOSurfaceInfoEXT import{};
    if (shareSurface) {
        slot.surface = platform::SharedSurface::create(width, height);
        if (!slot.surface) return false;
        import = {VK_STRUCTURE_TYPE_IMPORT_METAL_IO_SURFACE_INFO_EXT, nullptr,
                  static_cast<IOSurfaceRef>(slot.surface->handle())};
    }
    VkImageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.pNext = shareSurface ? &import : nullptr;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_B8G8R8A8_UNORM;
    info.extent = {width, height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!shareSurface) info.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateImage(context.device, &info, nullptr, &slot.image) == VK_SUCCESS) {
        VkMemoryRequirements needs{};
        vkGetImageMemoryRequirements(context.device, slot.image, &needs);
        const VkMemoryDedicatedAllocateInfo dedicated{
            VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, slot.image, VK_NULL_HANDLE};
        const auto flags = shareSurface
                               ? VkMemoryPropertyFlags{}
                               : VkMemoryPropertyFlags{VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT};
        const auto type = memoryType(needs.memoryTypeBits, flags);
        const VkMemoryAllocateInfo allocate{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                                            shareSurface ? &dedicated : nullptr, needs.size, type};
        if (type != VK_MAX_MEMORY_TYPES &&
            vkAllocateMemory(context.device, &allocate, nullptr, &slot.memory) == VK_SUCCESS &&
            vkBindImageMemory(context.device, slot.image, slot.memory, 0) == VK_SUCCESS &&
            (shareSurface || stage(slot, width, height))) {
            slot.width = width;
            slot.height = height;
            return true;
        }
    }
    releaseImage(slot);
    return false;
}

// The commands that copy the core's image into the slot's surface and give it back as it was.
void VulkanCore::Impl::record(const Slot& slot, unsigned width, unsigned height) const {
    const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                         VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    vkBeginCommandBuffer(slot.commands, &begin);
    const auto& range = image.create_info.subresourceRange;
    const auto barrier = [](VkImage of, VkImageLayout from, VkImageLayout to, VkAccessFlags before,
                            VkAccessFlags after, std::uint32_t mip, std::uint32_t layer) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcAccessMask = before;
        b.dstAccessMask = after;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = of;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, layer, 1};
        return b;
    };
    const VkImage source = image.create_info.image;
    // An image in the GENERAL layout stays in it: the core may be reading it.
    const VkImageLayout reading = image.image_layout == VK_IMAGE_LAYOUT_GENERAL
                                      ? VK_IMAGE_LAYOUT_GENERAL
                                      : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    const std::array before{
        barrier(source, image.image_layout, reading, VK_ACCESS_MEMORY_WRITE_BIT,
                VK_ACCESS_TRANSFER_READ_BIT, range.baseMipLevel, range.baseArrayLayer),
        barrier(slot.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                VK_ACCESS_TRANSFER_WRITE_BIT, 0, 0)};
    vkCmdPipelineBarrier(slot.commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                         static_cast<std::uint32_t>(before.size()), before.data());
    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, range.baseMipLevel, range.baseArrayLayer, 1};
    blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = blit.dstOffsets[1] = {static_cast<std::int32_t>(width),
                                               static_cast<std::int32_t>(height), 1};
    vkCmdBlitImage(slot.commands, source, reading, slot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   1, &blit, VK_FILTER_NEAREST);
    const std::array after{
        barrier(source, reading, image.image_layout, VK_ACCESS_TRANSFER_READ_BIT,
                VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, range.baseMipLevel,
                range.baseArrayLayer),
        barrier(slot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                shareSurface ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                shareSurface ? VK_ACCESS_MEMORY_READ_BIT : VK_ACCESS_TRANSFER_READ_BIT, 0, 0)};
    vkCmdPipelineBarrier(slot.commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
                         static_cast<std::uint32_t>(after.size()), after.data());
    if (slot.staging) {
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {width, height, 1};
        vkCmdCopyImageToBuffer(slot.commands, slot.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               slot.staging, 1, &copy);
        const VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr,
                                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT};
        vkCmdPipelineBarrier(slot.commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, nullptr, 0, nullptr);
    }
    vkEndCommandBuffer(slot.commands);
}

void VulkanCore::Impl::fillInterface() {
    interface.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN;
    interface.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
    interface.handle = this;
    interface.instance = instance;
    interface.gpu = context.gpu;
    interface.device = context.device;
    interface.get_device_proc_addr = vkGetDeviceProcAddr;
    interface.get_instance_proc_addr = getInstanceProcAddr();
    interface.queue = context.queue;
    interface.queue_index = context.queue_family_index;
    interface.set_image = [](void* handle, const retro_vulkan_image* set, std::uint32_t count,
                             const VkSemaphore* semaphores, std::uint32_t) {
        auto& self = *static_cast<Impl*>(handle);
        const std::scoped_lock lock(self.mutex);
        self.imageSet = set != nullptr;
        if (set) self.image = *set;
        self.waitFor.assign(semaphores, semaphores + count);
    };
    interface.get_sync_index = [](void* handle) {
        auto& self = *static_cast<Impl*>(handle);
        const std::scoped_lock lock(self.mutex);
        return self.index;
    };
    interface.get_sync_index_mask = [](void*) { return (1u << kFrames) - 1; };
    interface.set_command_buffers = [](void* handle, std::uint32_t count,
                                       const VkCommandBuffer* commands) {
        auto& self = *static_cast<Impl*>(handle);
        const std::scoped_lock lock(self.mutex);
        self.coreCommands.assign(commands, commands + count);
    };
    interface.wait_sync_index = [](void* handle) {
        auto& self = *static_cast<Impl*>(handle);
        const std::scoped_lock lock(self.mutex);
        self.finish(self.slots[self.index]);
    };
    interface.lock_queue = [](void* handle) { static_cast<Impl*>(handle)->queueMutex.lock(); };
    interface.unlock_queue = [](void* handle) { static_cast<Impl*>(handle)->queueMutex.unlock(); };
    interface.set_signal_semaphore = [](void* handle, VkSemaphore semaphore) {
        auto& self = *static_cast<Impl*>(handle);
        const std::scoped_lock lock(self.mutex);
        self.signal = semaphore;
    };
}

VulkanCore::Impl::~Impl() {
    if (context.device && vkDestroyDevice) {
        if (vkDeviceWaitIdle) vkDeviceWaitIdle(context.device);
        for (auto& slot : slots) {
            releaseImage(slot);
            if (slot.done) vkDestroyFence(context.device, slot.done, nullptr);
        }
        if (pool) vkDestroyCommandPool(context.device, pool, nullptr);
        vkDestroyDevice(context.device, nullptr);
    }
    if (!oldTextures.empty()) {
        glDeleteTextures(static_cast<GLsizei>(oldTextures.size()), oldTextures.data());
    }
    if (windowless) vkDestroySurfaceKHR(instance, windowless, nullptr);
    if (instance && vkDestroyInstance) vkDestroyInstance(instance, nullptr);
}

VulkanCore::VulkanCore(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
VulkanCore::~VulkanCore() = default;

namespace {

// What a core does with create_device2, at its simplest: the first GPU that can draw.
bool trialDevice(retro_vulkan_context* context, VkInstance instance, VkPhysicalDevice, VkSurfaceKHR,
                 PFN_vkGetInstanceProcAddr, retro_vulkan_create_device_wrapper_t make,
                 void* opaque) {
    const auto gpus =
        instanceFunction<PFN_vkEnumeratePhysicalDevices>(instance, "vkEnumeratePhysicalDevices");
    const auto queues = instanceFunction<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
        instance, "vkGetPhysicalDeviceQueueFamilyProperties");
    const auto deviceFunction =
        instanceFunction<PFN_vkGetDeviceProcAddr>(instance, "vkGetDeviceProcAddr");
    std::uint32_t count = 1;
    if (!gpus || !queues || !deviceFunction || gpus(instance, &count, &context->gpu) < 0 ||
        count == 0) {
        return false;
    }
    std::array<VkQueueFamilyProperties, 8> families{};
    count = static_cast<std::uint32_t>(families.size());
    queues(context->gpu, &count, families.data());
    const auto family = std::find_if(families.begin(), families.begin() + count, [](const auto& f) {
        return (f.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
    });
    if (family == families.begin() + count) return false;
    context->queue_family_index = static_cast<std::uint32_t>(family - families.begin());

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue{};
    queue.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue.queueFamilyIndex = context->queue_family_index;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    VkDeviceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    context->device = make(context->gpu, opaque, &info);
    const auto getQueue = context->device ? reinterpret_cast<PFN_vkGetDeviceQueue>(
                                                deviceFunction(context->device, "vkGetDeviceQueue"))
                                          : nullptr;
    if (!getQueue) return false;
    getQueue(context->device, context->queue_family_index, 0, &context->queue);
    return true;
}

} // namespace

bool VulkanCore::available() {
    static const bool works = [] {
        if (!getInstanceProcAddr()) return false;
        retro_hw_render_context_negotiation_interface_vulkan trial{};
        trial.interface_version = 2;
        trial.create_device2 = &trialDevice;
        std::string error;
        Impl impl;
        const bool made = impl.createInstance(trial, error) && impl.createDevice(trial, error) &&
                          impl.createSlots(error);
        if (made && impl.fit(impl.slots[0], 16, 16)) return true;
        log::warn("Vulkan can't be used: {}",
                  made ? "a picture can't be shared with OpenGL" : error);
        return false;
    }();
    return works;
}

std::unique_ptr<VulkanCore>
VulkanCore::create(const retro_hw_render_context_negotiation_interface* negotiation,
                   std::string& error) {
    if (!available()) {
        error = "this system has no Vulkan that retroZ can use";
        return nullptr;
    }
    const auto* core =
        reinterpret_cast<const retro_hw_render_context_negotiation_interface_vulkan*>(negotiation);
    if (!core || core->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN ||
        !(core->create_device || (core->interface_version >= 2 && core->create_device2))) {
        error = "the core doesn't make its own Vulkan device, which retroZ needs it to";
        return nullptr;
    }
    auto impl = std::make_unique<Impl>();
    if (!impl->createInstance(*core, error) || !impl->createDevice(*core, error) ||
        !impl->createSlots(error)) {
        return nullptr;
    }
    impl->fillInterface();
    return std::unique_ptr<VulkanCore>(new VulkanCore(std::move(impl)));
}

const retro_hw_render_interface* VulkanCore::renderInterface() const {
    return reinterpret_cast<const retro_hw_render_interface*>(&impl_->interface);
}

const std::string& VulkanCore::deviceName() const { return impl_->deviceName; }

void VulkanCore::frameReady(unsigned width, unsigned height) {
    auto& self = *impl_;
    const std::scoped_lock lock(self.mutex);
    if (!self.imageSet || width == 0 || height == 0) return;
    auto& slot = self.slots[self.index];
    self.finish(slot);
    if (!self.fit(slot, width, height)) {
        log::error("Could not share a {}x{} Vulkan picture with OpenGL", width, height);
        return;
    }
    slot.uploaded = false;
    self.record(slot, width, height);

    std::vector<VkCommandBuffer> commands = std::move(self.coreCommands);
    self.coreCommands.clear();
    commands.push_back(slot.commands);
    const std::vector<VkPipelineStageFlags> stages(self.waitFor.size(),
                                                   VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = static_cast<std::uint32_t>(self.waitFor.size());
    submit.pWaitSemaphores = self.waitFor.data();
    submit.pWaitDstStageMask = stages.data();
    submit.commandBufferCount = static_cast<std::uint32_t>(commands.size());
    submit.pCommandBuffers = commands.data();
    submit.signalSemaphoreCount = self.signal ? 1 : 0;
    submit.pSignalSemaphores = &self.signal;
    self.vkResetFences(self.context.device, 1, &slot.done);
    VkResult result = VK_SUCCESS;
    {
        const std::scoped_lock queue(self.queueMutex);
        result = self.vkQueueSubmit(self.context.queue, 1, &submit, slot.done);
    }
    self.waitFor.clear();
    self.signal = VK_NULL_HANDLE;
    if (result != VK_SUCCESS) {
        log::error("vkQueueSubmit failed ({})", static_cast<int>(result));
        return;
    }
    slot.pending = true;
    self.newest = static_cast<int>(self.index);
    self.index = (self.index + 1) % kFrames;
}

VulkanCore::Picture VulkanCore::picture() {
    auto& self = *impl_;
    const std::scoped_lock lock(self.mutex);
    if (!self.oldTextures.empty()) {
        glDeleteTextures(static_cast<GLsizei>(self.oldTextures.size()), self.oldTextures.data());
        self.oldTextures.clear();
    }
    if (self.newest < 0) return {};
    auto& slot = self.slots[static_cast<std::size_t>(self.newest)];
    if (!slot.image) return {};
    // OpenGL's work must come after the copy on the GPU, but needn't wait for it here.
    if (slot.pending) {
        if (self.metalQueue) {
            platform::waitUntilScheduled(self.metalQueue);
        } else {
            self.finish(slot);
        }
    }
    if (!slot.texture) glGenTextures(1, &slot.texture);
    if (slot.pixels && !slot.uploaded) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_RECTANGLE, slot.texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        if (slot.attached) {
            glTexSubImage2D(GL_TEXTURE_RECTANGLE, 0, 0, 0, static_cast<GLsizei>(slot.width),
                            static_cast<GLsizei>(slot.height), GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                            slot.pixels);
        } else {
            glTexImage2D(GL_TEXTURE_RECTANGLE, 0, GL_RGBA8, static_cast<GLsizei>(slot.width),
                         static_cast<GLsizei>(slot.height), 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                         slot.pixels);
            slot.attached = true;
        }
        glBindTexture(GL_TEXTURE_RECTANGLE, 0);
        slot.uploaded = true;
    }
    if (slot.surface && !slot.attached) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_RECTANGLE, slot.texture);
        slot.attached = slot.surface->attachToTexture();
        glBindTexture(GL_TEXTURE_RECTANGLE, 0);
        if (!slot.attached) {
            log::error("OpenGL could not open the Vulkan core's picture");
            return {};
        }
    }
    return {slot.texture, slot.width, slot.height};
}

} // namespace retroz::video
