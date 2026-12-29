#include "platform/SharedSurface.h"

#include "platform/Platform.h"

#if defined(__APPLE__)
// OpenGL is deprecated on macOS, but it is what retroZ draws with.
#define GL_SILENCE_DEPRECATION
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <OpenGL/CGLCurrent.h>
#include <OpenGL/CGLIOSurface.h>
#include <OpenGL/gl3.h>
#include <objc/message.h>
#include <objc/runtime.h>

extern "C" void* objc_autoreleasePoolPush(void);
extern "C" void objc_autoreleasePoolPop(void* pool);
#elif defined(_WIN32)
#include <windows.h>
#endif

namespace retroz::platform {

#if defined(__APPLE__)

namespace {

void setNumber(CFMutableDictionaryRef properties, CFStringRef key, std::int64_t value) {
    CFNumberRef number = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &value);
    CFDictionarySetValue(properties, key, number);
    CFRelease(number);
}

} // namespace

bool SharedSurface::available() { return true; }

std::unique_ptr<SharedSurface> SharedSurface::create(unsigned width, unsigned height) {
    if (width == 0 || height == 0) return nullptr;
    CFMutableDictionaryRef properties = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const std::size_t rowBytes = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, width * 4ull);
    setNumber(properties, kIOSurfaceWidth, width);
    setNumber(properties, kIOSurfaceHeight, height);
    setNumber(properties, kIOSurfaceBytesPerElement, 4);
    setNumber(properties, kIOSurfaceBytesPerRow, static_cast<std::int64_t>(rowBytes));
    setNumber(properties, kIOSurfacePixelFormat, 'BGRA');
    IOSurfaceRef surface = IOSurfaceCreate(properties);
    CFRelease(properties);
    if (!surface) return nullptr;
    return std::unique_ptr<SharedSurface>(new SharedSurface(surface, width, height));
}

SharedSurface::~SharedSurface() { CFRelease(static_cast<IOSurfaceRef>(handle_)); }

bool SharedSurface::attachToTexture() const {
    return CGLTexImageIOSurface2D(CGLGetCurrentContext(), GL_TEXTURE_RECTANGLE, GL_RGBA8,
                                  static_cast<GLsizei>(width_), static_cast<GLsizei>(height_),
                                  GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                                  static_cast<IOSurfaceRef>(handle_), 0) == kCGLNoError;
}

void waitUntilScheduled(void* metalCommandQueue) {
    if (!metalCommandQueue) return;
    // A queue runs its buffers in order, so an empty one is scheduled after all before it.
    void* pool = objc_autoreleasePoolPush();
    const auto send = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend);
    if (id buffer = send(static_cast<id>(metalCommandQueue), sel_registerName("commandBuffer"))) {
        send(buffer, sel_registerName("commit"));
        send(buffer, sel_registerName("waitUntilScheduled"));
    }
    objc_autoreleasePoolPop(pool);
}

std::vector<std::filesystem::path> vulkanLibraries() {
    constexpr const char* kName = "libMoltenVK.dylib";
    std::vector<std::filesystem::path> found;
    // In the app (Contents/Frameworks), then Homebrew's on Apple Silicon and on Intel.
    for (const auto& dir :
         {executableDir().parent_path() / "Frameworks", std::filesystem::path("/opt/homebrew/lib"),
          std::filesystem::path("/usr/local/lib")}) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(dir / kName, ec)) found.push_back(dir / kName);
    }
    return found;
}

#else

bool SharedSurface::available() { return false; }
std::unique_ptr<SharedSurface> SharedSurface::create(unsigned, unsigned) { return nullptr; }
SharedSurface::~SharedSurface() = default;
bool SharedSurface::attachToTexture() const { return false; }
void waitUntilScheduled(void*) {}
std::vector<std::filesystem::path> vulkanLibraries() {
#if defined(_WIN32)
    // Use the system loader even when a game is launched from an untrusted folder.
    wchar_t directory[MAX_PATH];
    const UINT size = GetSystemDirectoryW(directory, MAX_PATH);
    if (size != 0 && size < MAX_PATH) {
        return {std::filesystem::path(directory) / "vulkan-1.dll"};
    }
    return {};
#else
    return {"libvulkan.so.1"};
#endif
}

#endif

} // namespace retroz::platform
