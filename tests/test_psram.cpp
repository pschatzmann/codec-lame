// The big buffers must be allocated in PSRAM, with a fallback to the RAM
#include <cstdio>
#include <vector>

#include "MP3EncoderLAME.h"
#include "esp_heap_caps.h"

static bool has_psram = true;
static std::vector<size_t> psram;

void* heap_caps_calloc(size_t count, size_t size, int) {
  if (!has_psram) return nullptr;
  psram.push_back(count * size);
  return calloc(count, size);
}

static size_t received = 0;

static bool encode() {
  received = 0;
  liblame::MP3EncoderLAME mp3([](uint8_t*, size_t len) { received += len; });
  liblame::AudioInfo info;
  std::vector<int16_t> pcm(16000, 1000);
  if (!mp3.begin(info)) return false;
  mp3.write(pcm.data(), pcm.size() * sizeof(int16_t));
  return received > 0;
}

static bool allocated(size_t min_size) {
  for (size_t size : psram)
    if (size >= min_size) return true;
  return false;
}

int main() {
  int failures = 0;
  if (!encode()) ++failures, printf("FAILED: encoding with PSRAM\n");
  // quantization tables and stack hack
  if (!allocated(60000) || !allocated(STACKHACK_SIZE))
    ++failures, printf("FAILED: big buffers are not in PSRAM\n");
  for (size_t size : psram)
    if (size <= ESP_PSRAM_ENABLE_LIMIT)
      ++failures, printf("FAILED: small allocation in PSRAM: %zu\n", size);

  has_psram = false;
  if (!encode()) ++failures, printf("FAILED: encoding without PSRAM\n");

  printf("%s: %d failures\n", failures == 0 ? "OK" : "FAILED", failures);
  return failures == 0 ? 0 : 1;
}
