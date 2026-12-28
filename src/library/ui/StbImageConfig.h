/* How stb_image is built: PNG and JPEG from memory, and nothing over 8192 pixels a side. */
#ifndef RETROZ_STB_IMAGE_CONFIG_H
#define RETROZ_STB_IMAGE_CONFIG_H
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 8192
#endif
