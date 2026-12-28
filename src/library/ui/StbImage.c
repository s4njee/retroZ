/* stb_image's implementation, in a translation unit of its own so its code is built without
   retroZ's warnings (see CMakeLists.txt). The header is vendored unmodified. */
#include "library/ui/StbImageConfig.h"
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
