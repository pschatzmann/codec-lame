// Platform specific functions which are used by the Arduino port of LAME
#include <stdio.h>
#include <stdlib.h>
#include "liblame/lame.h"
#include "liblame/log.h"

// ESP_PLATFORM covers ESP-IDF builds without Arduino
#if defined(ESP32) || defined(ESP_PLATFORM)
#include "esp_heap_caps.h"
#define LAME_PSRAM_ESP32
#endif

// defines RP2350_PSRAM_CS for the boards with PSRAM
#if defined(ARDUINO) && (defined(ESP32) || defined(ARDUINO_ARCH_RP2040))
#include "Arduino.h"
#endif

#if defined(ARDUINO) && defined(ESP32)
int getFreeHeap() { return ESP.getFreeHeap(); }
#else
int getFreeHeap() { return 0; }
#endif

void lame_abort() {
#ifdef ARDUINO
  // endless loop
  while (true) {
  }
#else
  exit(-1);
#endif
}

void* debug_calloc(size_t count, size_t size);

/// provides zeroed memory from PSRAM or nullptr if not available
static void* psram_calloc(size_t count, size_t size) {
#if defined(LAME_PSRAM_ESP32)
  return heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM);
#elif defined(ARDUINO_ARCH_RP2040) && defined(RP2350_PSRAM_CS)
  return pcalloc(count, size);
#else
  return nullptr;
#endif
}

/// provides zeroed internal RAM, or nullptr if this would not leave
/// LAME_INTERNAL_RAM_RESERVE bytes free
static void* internal_calloc(size_t count, size_t size) {
#if LAME_INTERNAL_RAM_RESERVE >= 0
  size_t needed = count * size + LAME_INTERNAL_RAM_RESERVE;
#if defined(LAME_PSRAM_ESP32)
  const int caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  if (heap_caps_get_free_size(caps) >= needed)
    return heap_caps_calloc(count, size, caps);
#elif defined(ARDUINO_ARCH_RP2040) && defined(RP2350_PSRAM_CS)
  if ((size_t)rp2040.getFreeHeap() >= needed) return calloc(count, size);
#endif
#endif
  return nullptr;
}

/// calloc for data which is used all the time: the internal RAM is much faster
/// than PSRAM. Release the result with free()
void* lame_fast_calloc(size_t count, size_t size) {
  void* result = internal_calloc(count, size);
  if (result == nullptr) result = debug_calloc(count, size);
  return result;
}

/// calloc which uses PSRAM for big allocations: release the result with free()
void* debug_calloc(size_t count, size_t size) {
  void* result = nullptr;
  if (ESP_PSRAM_ENABLE_LIMIT > 0 && count * size > ESP_PSRAM_ENABLE_LIMIT) {
    result = psram_calloc(count, size);
  }
  // small allocation or no PSRAM available
  if (result == nullptr) result = calloc(count, size);

  if (result == nullptr) {
    lame_errorf(nullptr, "calloc(%u,%u) failed", (unsigned)count,
                (unsigned)size);
  }
#if USE_DEBUG_ALLOC
  printf("==> calloc(%u,%u) -> %p\n", (unsigned)count, (unsigned)size, result);
#endif
  return result;
}
