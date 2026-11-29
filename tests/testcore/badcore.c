/* A shared library that looks like the start of a libretro core but is missing most of the API.
 * Used to test that retroZ rejects it with a clear error. */
#include <libretro.h>

RETRO_API unsigned retro_api_version(void) { return RETRO_API_VERSION; }
RETRO_API void retro_init(void) {}
