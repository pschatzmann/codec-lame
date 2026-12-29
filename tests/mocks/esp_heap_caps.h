// Simulates the ESP32 allocator to test the PSRAM usage on the desktop
#pragma once
#include <stddef.h>
#include <stdlib.h>

#define MALLOC_CAP_SPIRAM 1

#ifdef __cplusplus
extern "C"
#endif
void* heap_caps_calloc(size_t count, size_t size, int caps);
