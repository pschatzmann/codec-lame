// Simulates the ESP32 allocator to test the PSRAM usage on the desktop
#pragma once
#include <stddef.h>
#include <stdlib.h>

#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4

#ifdef __cplusplus
extern "C"
#endif
void* heap_caps_calloc(size_t count, size_t size, int caps);
#ifdef __cplusplus
extern "C"
#endif
size_t heap_caps_get_free_size(int caps);
