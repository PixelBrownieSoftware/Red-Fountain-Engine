#ifdef _WIN32
/* The engine is single-threaded; avoid Windows TLS runtime dependency. */
#define STBI_NO_THREAD_LOCALS
#endif
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
