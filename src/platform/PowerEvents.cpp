#include "platform/PowerEvents.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <commctrl.h>
#endif

namespace retroz::platform {

#if defined(_WIN32)
namespace {

LRESULT CALLBACK powerMessage(HWND window, UINT message, WPARAM type, LPARAM param, UINT_PTR,
                              DWORD_PTR eventType) {
    // Windows may also send PBT_APMRESUMESUSPEND after the automatic resume.
    if (message == WM_POWERBROADCAST &&
        (type == PBT_APMSUSPEND || type == PBT_APMRESUMEAUTOMATIC)) {
        SDL_Event event{};
        event.type = static_cast<Uint32>(eventType);
        event.user.code = static_cast<Sint32>(type == PBT_APMSUSPEND ? PowerEvents::Change::Suspend
                                                                     : PowerEvents::Change::Resume);
        SDL_PushEvent(&event);
    }
    return DefSubclassProc(window, message, type, param);
}

} // namespace
#endif

PowerEvents::PowerEvents(SDL_Window* window) {
#if defined(_WIN32)
    const auto nativeWindow = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!nativeWindow) return;
    const auto eventType = SDL_RegisterEvents(1);
    if (eventType == 0 || !SetWindowSubclass(nativeWindow, powerMessage, 0, eventType)) return;
    window_ = nativeWindow;
    eventType_ = eventType;
    notification_ = RegisterSuspendResumeNotification(nativeWindow, DEVICE_NOTIFY_WINDOW_HANDLE);
#else
    (void)window;
#endif
}

PowerEvents::~PowerEvents() {
#if defined(_WIN32)
    if (notification_) UnregisterSuspendResumeNotification(notification_);
    if (window_) RemoveWindowSubclass(static_cast<HWND>(window_), powerMessage, 0);
#endif
}

PowerEvents::Change PowerEvents::change(const SDL_Event& event) const {
    if (eventType_ == 0 || event.type != eventType_) return Change::None;
    return static_cast<Change>(event.user.code);
}

} // namespace retroz::platform
