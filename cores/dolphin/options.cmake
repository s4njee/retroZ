# How retroZ builds Dolphin's libretro core: a CMake initial-cache file, passed with -C by
# tools/install-dolphin.py (players with a checkout, CI and packaging alike). See
# docs/dolphin-plan.md, decision 4 and E12.3.

# The libretro core. The fork's LIBRETRO option also turns off Qt, NoGUI, tests, the CLI tool,
# analytics, the auto-updater, Discord, RetroAchievements, UPnP, LLVM, frame-dump encoding,
# evdev, cubeb, ALSA, PulseAudio and SDL; install-dolphin.py checks they stayed off.
set(LIBRETRO ON CACHE BOOL "")

# Bundled libraries only (the Externals in externals.txt), so the core runs on any machine
# retroZ's packages do.
set(USE_SYSTEM_LIBS OFF CACHE STRING "")

# The Game Boy Advance link through mGBA is backlog Q11.
set(USE_MGBA OFF CACHE BOOL "")

# Real Wii Remotes over Bluetooth are backlog Q10.
set(ENABLE_BLUEZ OFF CACHE BOOL "")

# retroZ gives the core its GL context, so Dolphin's own X11 and EGL window code isn't needed.
set(ENABLE_X11 OFF CACHE BOOL "")
set(ENABLE_EGL OFF CACHE BOOL "")

# udev's hardware database (controller names) and libsystemd (a netplay traversal-server
# watchdog) would tie the core to the build machine's libraries.
set(ENABLE_HWDB OFF CACHE BOOL "")
set(CMAKE_DISABLE_FIND_PACKAGE_SYSTEMD ON CACHE BOOL "")

# minizip-ng would otherwise pick up the system's zlib-ng instead of the bundled zlib.
set(CMAKE_DISABLE_FIND_PACKAGE_ZLIBNG ON CACHE BOOL "")
