// Device test: encodes a sine wave with the MP3 encoder of arduino-audio-tools.
// The MP3 data is sent base64 encoded to the host, which decodes and checks it
// (see ../run_esp32.py).
#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3LAME.h"
#include "esp_heap_caps.h"
#include "mbedtls/base64.h"

const int seconds = 3;

/// collects the encoded data
class Recorder : public Print {
 public:
  static const size_t size = 64 * 1024;
  uint8_t *data = nullptr;
  size_t len = 0;
  bool overflow = false;

  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *in, size_t n) override {
    if (len + n > size) {
      overflow = true;
      return 0;
    }
    memcpy(data + len, in, n);
    len += n;
    return n;
  }
} recorder;

void printMemory(const char *when) {
  Serial.printf("MEM %s heap=%u psram=%u\n", when, (unsigned)ESP.getFreeHeap(),
                (unsigned)ESP.getFreePsram());
}

void dump() {
  const size_t chunk = 57;
  unsigned char line[80];
  for (size_t pos = 0; pos < recorder.len; pos += chunk) {
    size_t n = min(chunk, recorder.len - pos), out = 0;
    mbedtls_base64_encode(line, sizeof(line), &out, recorder.data + pos, n);
    Serial.printf("B64 %s\n", line);
  }
}

void test(const char *name, int rate, int channels, bool send) {
  recorder.len = 0;
  SineWaveGenerator<int16_t> sine(10000);
  GeneratedSoundStream<int16_t> sound(sine);
  MP3EncoderLAME mp3;
  EncodedAudioStream encoder(&recorder, &mp3);

  AudioInfo info(rate, channels, 16);
  sine.begin(info, 440);
  sound.begin(info);
  uint32_t heap = ESP.getFreeHeap(), psram = ESP.getFreePsram();
  uint32_t start = millis();
  if (!encoder.begin(info)) {
    Serial.printf("RESULT %s FAILED begin\n", name);
    return;
  }
  uint32_t init_ms = millis() - start;

  static uint8_t pcm[1024];
  size_t total = (size_t)rate * channels * sizeof(int16_t) * seconds;
  uint32_t encode_us = 0;
  uint32_t used_heap = 0, used_psram = 0;
  for (size_t done = 0; done < total; done += sizeof(pcm)) {
    sound.readBytes(pcm, sizeof(pcm));
    uint32_t t = micros();
    encoder.write(pcm, sizeof(pcm));
    encode_us += micros() - t;
    if (done == 0) {
      used_heap = heap - ESP.getFreeHeap();
      used_psram = psram - ESP.getFreePsram();
    }
    delay(1);  // feed the watchdog
  }
  encoder.end();

  Serial.printf(
      "RESULT %s bytes=%u overflow=%d init_ms=%u encode_ms=%u audio_ms=%d "
      "used_heap=%u used_psram=%u leak_heap=%d leak_psram=%d stack_free=%u\n",
      name, (unsigned)recorder.len, recorder.overflow, (unsigned)init_ms,
      (unsigned)(encode_us / 1000), seconds * 1000, (unsigned)used_heap,
      (unsigned)used_psram, (int)(heap - ESP.getFreeHeap()),
      (int)(psram - ESP.getFreePsram()),
      (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  if (send) dump();
  Serial.printf("END %s\n", name);
}

/// the quality which is defined in AudioTools must reach the encoder
void testQuality(int quality) {
  SineWaveGenerator<int16_t> sine(10000);
  GeneratedSoundStream<int16_t> sound(sine);
  MP3EncoderLAME mp3;
  EncodedAudioStream encoder(&recorder, &mp3);
  AudioInfo info(16000, 1, 16);
  sine.begin(info, 440);
  sound.begin(info);
  recorder.len = 0;
  mp3.audioInfoExt().quality = quality;
  if (!encoder.begin(info)) return;
  static uint8_t pcm[1024];
  uint32_t us = 0;
  for (int i = 0; i < 32; i++) {
    sound.readBytes(pcm, sizeof(pcm));
    uint32_t t = micros();
    encoder.write(pcm, sizeof(pcm));
    us += micros() - t;
    delay(1);
  }
  encoder.end();
  Serial.printf("QUALITY %d encode_ms=%u\n", quality, (unsigned)(us / 1000));
}

/// all bitrate modes including flush must work with the default loop stack
void testMode(const char *name, vbr_mode mode) {
  static int16_t pcm[1152];
  static uint8_t mp3[9000];
  lame_t lame = lame_init();
  lame_set_in_samplerate(lame, 16000);
  lame_set_num_channels(lame, 1);
  lame_set_mode(lame, MONO);
  lame_set_VBR(lame, mode);
  int errors = lame_init_params(lame) < 0;
  int bytes = 0;
  for (int f = 0; f < 20 && !errors; f++) {
    for (int i = 0; i < 1152; i++)
      pcm[i] = 10000 * sinf(2 * PI * 440 * (f * 1152 + i) / 16000);
    int n = lame_encode_buffer(lame, pcm, pcm, 1152, mp3, sizeof(mp3));
    errors += n < 0;
    bytes += n;
    delay(1);
  }
  int n = lame_encode_flush(lame, mp3, sizeof(mp3));
  errors += n < 0;
  lame_close(lame);
  Serial.printf("MODE %s errors=%d bytes=%d stack_free=%u\n", name, errors,
                bytes + n, (unsigned)uxTaskGetStackHighWaterMark(nullptr));
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  AudioToolsLogger.begin(Serial, AudioToolsLogLevel::Warning);
  recorder.data = (uint8_t *)malloc(Recorder::size);
  Serial.printf("START psram_size=%u\n", (unsigned)ESP.getPsramSize());
  printMemory("start");
  test("mono16k", 16000, 1, true);
  test("stereo44k", 44100, 2, true);
  // a second run must not use more memory
  printMemory("before_repeat");
  for (int i = 0; i < 3; ++i) test("repeat", 16000, 1, false);
  printMemory("end");
  testQuality(0);
  testQuality(9);
  testMode("cbr", vbr_off);
  testMode("abr", vbr_abr);
  testMode("vbr_old", vbr_rh);
  testMode("vbr_new", vbr_mtrh);
  Serial.println("DONE");
}

void loop() { delay(1000); }
