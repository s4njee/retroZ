/*
 * A Vulkan libretro core for retroZ's tests. It makes its device through version 2 of the
 * negotiation interface, as Dolphin does, and shows glcore.c's picture: 320x240, the top half
 * green and the bottom half red, with a blue square in the top right corner. The bottom left
 * corner holds the frame number instead, as a color.
 *
 * It keeps the GPU busy for a while before it draws each frame, so that a frontend which reads
 * the picture too early gets an older one. retro_reset() makes the picture larger.
 */
#define VK_NO_PROTOTYPES
#include <libretro.h>
#include <libretro_vulkan.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define WIDTH 320
#define HEIGHT 240
#define MARK 20
#define MAX_FRAMES 8
#define BUSY_COPIES 300

#define FUNCTIONS(X)                                                                               \
    X(vkCreateImage)                                                                               \
    X(vkDestroyImage)                                                                              \
    X(vkGetImageMemoryRequirements)                                                                \
    X(vkCreateBuffer)                                                                              \
    X(vkDestroyBuffer)                                                                             \
    X(vkGetBufferMemoryRequirements)                                                               \
    X(vkAllocateMemory)                                                                            \
    X(vkFreeMemory)                                                                                \
    X(vkBindImageMemory)                                                                           \
    X(vkBindBufferMemory)                                                                          \
    X(vkMapMemory)                                                                                 \
    X(vkCreateCommandPool)                                                                         \
    X(vkDestroyCommandPool)                                                                        \
    X(vkAllocateCommandBuffers)                                                                    \
    X(vkBeginCommandBuffer)                                                                        \
    X(vkEndCommandBuffer)                                                                          \
    X(vkCmdPipelineBarrier)                                                                        \
    X(vkCmdCopyBufferToImage)                                                                      \
    X(vkQueueSubmit)                                                                               \
    X(vkQueueWaitIdle)
#define DECLARE(name) static PFN_##name name;
FUNCTIONS(DECLARE)

struct frame {
    VkImage image;
    VkDeviceMemory image_memory;
    VkBuffer buffer;
    VkDeviceMemory buffer_memory;
    uint32_t* pixels;
    VkCommandBuffer commands;
};

static retro_environment_t environ_cb;
static retro_video_refresh_t video_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t input_poll_cb;
static struct retro_hw_render_callback hw;
static const struct retro_hw_render_interface_vulkan* vulkan;
static VkPhysicalDeviceMemoryProperties memory_types;
static VkCommandPool pool;
static struct frame frame_data[MAX_FRAMES];
static unsigned frames, resets, scale;
static uint8_t system_ram[16];

static const VkApplicationInfo* get_application_info(void) {
    static VkApplicationInfo app;
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "retroZ Vulkan Test Core";
    app.apiVersion = VK_API_VERSION_1_1;
    return &app;
}

static bool create_device2(struct retro_vulkan_context* context, VkInstance instance,
                           VkPhysicalDevice gpu, VkSurfaceKHR surface,
                           PFN_vkGetInstanceProcAddr get,
                           retro_vulkan_create_device_wrapper_t create_device, void* opaque) {
    static const float priority = 1.0f;
    VkQueueFamilyProperties families[8];
    uint32_t count = 1, family;
    VkDeviceQueueCreateInfo queue;
    VkDeviceCreateInfo info;
    PFN_vkGetDeviceProcAddr get_device =
        (PFN_vkGetDeviceProcAddr)get(instance, "vkGetDeviceProcAddr");
#ifdef __APPLE__
    if (!surface) return false; /* Exercise the headless surface Dolphin expects on macOS. */
#else
    (void)surface; /* A surface is optional for offscreen libretro rendering. */
#endif
    if (!gpu && ((PFN_vkEnumeratePhysicalDevices)get(instance, "vkEnumeratePhysicalDevices"))(
                    instance, &count, &gpu) < 0) {
        return false;
    }
    count = 8;
    ((PFN_vkGetPhysicalDeviceQueueFamilyProperties)get(
        instance, "vkGetPhysicalDeviceQueueFamilyProperties"))(gpu, &count, families);
    for (family = 0; family < count; ++family) {
        if (families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) break;
    }
    if (family == count) return false;
    ((PFN_vkGetPhysicalDeviceMemoryProperties)get(instance, "vkGetPhysicalDeviceMemoryProperties"))(
        gpu, &memory_types);
    memset(&queue, 0, sizeof(queue));
    queue.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue.queueFamilyIndex = family;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    memset(&info, 0, sizeof(info));
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    context->gpu = gpu;
    context->device = create_device(gpu, opaque, &info);
    if (!context->device) return false;
    ((PFN_vkGetDeviceQueue)get_device(context->device, "vkGetDeviceQueue"))(context->device, family,
                                                                            0, &context->queue);
    context->queue_family_index = family;
    context->presentation_queue = context->queue;
    context->presentation_queue_family_index = family;
    return true;
}

#ifdef RETROZ_NEGOTIATION_V1
static const char* const* wanted_extensions;
static unsigned wanted_count;
static PFN_vkCreateDevice make_device;

static VkDevice VKAPI_CALL wrap_device(VkPhysicalDevice gpu, void* opaque,
                                       const VkDeviceCreateInfo* info) {
    VkDeviceCreateInfo with = *info;
    VkDevice device = VK_NULL_HANDLE;
    (void)opaque;
    with.enabledExtensionCount = wanted_count;
    with.ppEnabledExtensionNames = wanted_extensions;
    return make_device(gpu, &with, NULL, &device) == VK_SUCCESS ? device : VK_NULL_HANDLE;
}

/* Version 1: the core makes the device itself, with the extensions the frontend lists. */
static bool create_device1(struct retro_vulkan_context* context, VkInstance instance,
                           VkPhysicalDevice gpu, VkSurfaceKHR surface,
                           PFN_vkGetInstanceProcAddr get, const char** extensions, unsigned count,
                           const char** layers, unsigned layer_count,
                           const VkPhysicalDeviceFeatures* features) {
    (void)layers;
    (void)layer_count;
    (void)features;
    wanted_extensions = extensions;
    wanted_count = count;
    make_device = (PFN_vkCreateDevice)get(instance, "vkCreateDevice");
    return create_device2(context, instance, gpu, surface, get, wrap_device, NULL);
}

static const struct retro_hw_render_context_negotiation_interface_vulkan negotiation = {
    RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN,
    1,
    get_application_info,
    create_device1,
    NULL,
    NULL,
    NULL,
};
#else
static const struct retro_hw_render_context_negotiation_interface_vulkan negotiation = {
    RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN,
    RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN_VERSION,
    get_application_info,
    NULL,
    NULL,
    NULL,
    create_device2,
};
#endif

static VkDeviceMemory allocate(VkMemoryRequirements needs, VkMemoryPropertyFlags flags) {
    VkMemoryAllocateInfo info;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    memset(&info, 0, sizeof(info));
    info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    info.allocationSize = needs.size;
    for (; info.memoryTypeIndex < memory_types.memoryTypeCount; ++info.memoryTypeIndex) {
        if ((needs.memoryTypeBits & (1u << info.memoryTypeIndex)) &&
            (memory_types.memoryTypes[info.memoryTypeIndex].propertyFlags & flags) == flags) {
            break;
        }
    }
    vkAllocateMemory(vulkan->device, &info, NULL, &memory);
    return memory;
}

static void create_images(void) {
    const uint32_t width = WIDTH * scale, height = HEIGHT * scale;
    const uint32_t mask = vulkan->get_sync_index_mask(vulkan->handle);
    VkCommandPoolCreateInfo pool_info;
    memset(&pool_info, 0, sizeof(pool_info));
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = vulkan->queue_index;
    vkCreateCommandPool(vulkan->device, &pool_info, NULL, &pool);
    memset(frame_data, 0, sizeof(frame_data));
    for (unsigned i = 0; i < MAX_FRAMES; ++i) {
        struct frame* f = &frame_data[i];
        VkImageCreateInfo image;
        VkBufferCreateInfo buffer;
        VkMemoryRequirements needs;
        VkCommandBufferAllocateInfo commands;
        if (!(mask & (1u << i))) continue;
        memset(&image, 0, sizeof(image));
        image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        image.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
        image.imageType = VK_IMAGE_TYPE_2D;
        image.format = VK_FORMAT_R8G8B8A8_UNORM; /* not the frontend's byte order */
        image.extent.width = width;
        image.extent.height = height;
        image.extent.depth = 1;
        image.mipLevels = 1;
        image.arrayLayers = 1;
        image.samples = VK_SAMPLE_COUNT_1_BIT;
        image.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        vkCreateImage(vulkan->device, &image, NULL, &f->image);
        vkGetImageMemoryRequirements(vulkan->device, f->image, &needs);
        f->image_memory = allocate(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkBindImageMemory(vulkan->device, f->image, f->image_memory, 0);
        memset(&buffer, 0, sizeof(buffer));
        buffer.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        buffer.size = (VkDeviceSize)width * height * 4;
        buffer.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        vkCreateBuffer(vulkan->device, &buffer, NULL, &f->buffer);
        vkGetBufferMemoryRequirements(vulkan->device, f->buffer, &needs);
        f->buffer_memory = allocate(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkBindBufferMemory(vulkan->device, f->buffer, f->buffer_memory, 0);
        vkMapMemory(vulkan->device, f->buffer_memory, 0, VK_WHOLE_SIZE, 0, (void**)&f->pixels);
        memset(&commands, 0, sizeof(commands));
        commands.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        commands.commandPool = pool;
        commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        commands.commandBufferCount = 1;
        vkAllocateCommandBuffers(vulkan->device, &commands, &f->commands);
    }
}

static void destroy_images(void) {
    vulkan->lock_queue(vulkan->handle);
    vkQueueWaitIdle(vulkan->queue);
    vulkan->unlock_queue(vulkan->handle);
    for (unsigned i = 0; i < MAX_FRAMES; ++i) {
        struct frame* f = &frame_data[i];
        if (!f->image) continue;
        vkDestroyImage(vulkan->device, f->image, NULL);
        vkFreeMemory(vulkan->device, f->image_memory, NULL);
        vkDestroyBuffer(vulkan->device, f->buffer, NULL);
        vkFreeMemory(vulkan->device, f->buffer_memory, NULL);
    }
    vkDestroyCommandPool(vulkan->device, pool, NULL);
}

static void context_reset(void) {
    environ_cb(RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE, (void*)&vulkan);
#define LOAD(name) name = (PFN_##name)vulkan->get_device_proc_addr(vulkan->device, #name);
    FUNCTIONS(LOAD)
    create_images();
    ++resets;
}

static void context_destroy(void) {
    destroy_images();
    vulkan = NULL;
}

static void barrier(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b;
    memset(&b, 0, sizeof(b));
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = b.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                         0, NULL, 0, NULL, 1, &b);
}

RETRO_API void retro_set_environment(retro_environment_t cb) { environ_cb = cb; }
RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
RETRO_API void retro_set_audio_sample(retro_audio_sample_t cb) { (void)cb; }
RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_batch_cb = cb; }
RETRO_API void retro_set_input_poll(retro_input_poll_t cb) { input_poll_cb = cb; }
RETRO_API void retro_set_input_state(retro_input_state_t cb) { (void)cb; }
RETRO_API void retro_init(void) {
    frames = resets = 0;
    scale = 1;
}
RETRO_API void retro_deinit(void) {}
RETRO_API unsigned retro_api_version(void) { return RETRO_API_VERSION; }

RETRO_API void retro_get_system_info(struct retro_system_info* info) {
    memset(info, 0, sizeof(*info));
    info->library_name = "retroZ Vulkan Test Core";
    info->library_version = "1";
    info->valid_extensions = "rzvk";
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info* info) {
    memset(info, 0, sizeof(*info));
    info->geometry.base_width = info->geometry.max_width = WIDTH * scale;
    info->geometry.base_height = info->geometry.max_height = HEIGHT * scale;
    info->geometry.aspect_ratio = 4.0f / 3.0f;
    info->timing.fps = 60.0;
    info->timing.sample_rate = 44100.0;
}

RETRO_API void retro_set_controller_port_device(unsigned port, unsigned device) {
    (void)port;
    (void)device;
}

RETRO_API void retro_reset(void) {
    struct retro_system_av_info info;
    destroy_images();
    ++scale;
    create_images();
    retro_get_system_av_info(&info);
    environ_cb(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO, &info);
}

RETRO_API void retro_run(void) {
    static int16_t silence[2 * 735];
    struct retro_vulkan_image shown;
    struct frame* f;
    VkCommandBufferBeginInfo begin;
    VkBufferImageCopy copy;
    VkSubmitInfo submit;
    uint32_t width, height;
    input_poll_cb();
    ++frames;
    system_ram[0] = (uint8_t)frames;
    system_ram[1] = (uint8_t)resets;
    audio_batch_cb(silence, 735);

    vulkan->wait_sync_index(vulkan->handle);
    f = &frame_data[vulkan->get_sync_index(vulkan->handle)];
    width = WIDTH * scale;
    height = HEIGHT * scale;
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t rgba = y < height / 2 ? 0xFF00FF00u : 0xFF0000FFu;
            if (x >= width - MARK && y < MARK) rgba = 0xFFFF0000u;
            if (x < MARK && y >= height - MARK) rgba = 0xFF000000u | (frames & 0xFFu);
            f->pixels[y * width + x] = rgba;
        }
    }
    memset(&begin, 0, sizeof(begin));
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vkBeginCommandBuffer(f->commands, &begin);
    barrier(f->commands, f->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    memset(&copy, 0, sizeof(copy));
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.layerCount = 1;
    copy.imageExtent.width = width;
    copy.imageExtent.height = height;
    copy.imageExtent.depth = 1;
    for (unsigned i = 0; i < BUSY_COPIES; ++i) {
        vkCmdCopyBufferToImage(f->commands, f->buffer, f->image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        barrier(f->commands, f->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    }
    barrier(f->commands, f->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vkEndCommandBuffer(f->commands);
    memset(&submit, 0, sizeof(submit));
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &f->commands;
    vulkan->lock_queue(vulkan->handle);
    vkQueueSubmit(vulkan->queue, 1, &submit, VK_NULL_HANDLE);
    vulkan->unlock_queue(vulkan->handle);

    memset(&shown, 0, sizeof(shown));
    shown.image_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    shown.create_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    shown.create_info.image = f->image;
    shown.create_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    shown.create_info.format = VK_FORMAT_R8G8B8A8_UNORM;
    shown.create_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    shown.create_info.subresourceRange.levelCount = 1;
    shown.create_info.subresourceRange.layerCount = 1;
    vulkan->set_image(vulkan->handle, &shown, 0, NULL, vulkan->queue_index);
    video_cb(RETRO_HW_FRAME_BUFFER_VALID, width, height, 0);
}

RETRO_API size_t retro_serialize_size(void) { return 0; }
RETRO_API bool retro_serialize(void* data, size_t size) {
    (void)data;
    (void)size;
    return false;
}
RETRO_API bool retro_unserialize(const void* data, size_t size) {
    (void)data;
    (void)size;
    return false;
}
RETRO_API void retro_cheat_reset(void) {}
RETRO_API void retro_cheat_set(unsigned index, bool enabled, const char* code) {
    (void)index;
    (void)enabled;
    (void)code;
}

RETRO_API bool retro_load_game(const struct retro_game_info* game) {
    enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
    (void)game;
    if (!environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) return false;
    memset(&hw, 0, sizeof(hw));
    hw.context_type = RETRO_HW_CONTEXT_VULKAN;
    hw.version_major = VK_API_VERSION_1_1;
    hw.context_reset = context_reset;
    hw.context_destroy = context_destroy;
    hw.bottom_left_origin = true; /* as Dolphin says, though Vulkan's origin is at the top */
    return environ_cb(RETRO_ENVIRONMENT_SET_HW_RENDER, &hw) &&
           environ_cb(RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE,
                      (void*)&negotiation);
}

RETRO_API bool retro_load_game_special(unsigned type, const struct retro_game_info* info,
                                       size_t num) {
    (void)type;
    (void)info;
    (void)num;
    return false;
}
RETRO_API void retro_unload_game(void) {}
RETRO_API unsigned retro_get_region(void) { return RETRO_REGION_NTSC; }
RETRO_API void* retro_get_memory_data(unsigned id) {
    return id == RETRO_MEMORY_SYSTEM_RAM ? system_ram : NULL;
}
RETRO_API size_t retro_get_memory_size(unsigned id) {
    return id == RETRO_MEMORY_SYSTEM_RAM ? sizeof(system_ram) : 0;
}
