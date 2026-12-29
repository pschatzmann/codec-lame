// Desktop tests for the generated library: exits with 0 if all tests pass
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "MP3EncoderLAME.h"

static int failures = 0;

#define CHECK(condition, name)                                \
  do {                                                        \
    if (!(condition)) {                                       \
      printf("FAILED %s: %s (line %d)\n", (name).c_str(),     \
             #condition, __LINE__);                           \
      ++failures;                                             \
    }                                                         \
  } while (0)

/// interleaved sine: 440 Hz left, 1000 Hz right
static std::vector<int16_t> sine(int rate, int channels, int frames) {
  std::vector<int16_t> pcm(frames * channels);
  for (int i = 0; i < frames; ++i) {
    for (int ch = 0; ch < channels; ++ch) {
      double freq = ch == 0 ? 440.0 : 1000.0;
      pcm[i * channels + ch] = 10000 * sin(2 * M_PI * freq * i / rate);
    }
  }
  return pcm;
}

/// counts the MPEG layer III frames; returns -1 if the data is inconsistent
static int countFrames(const std::vector<uint8_t> &mp3) {
  static const int kbps1[] = {0,  32,  40,  48,  56,  64,  80,  96,
                              112, 128, 160, 192, 224, 256, 320};
  static const int kbps2[] = {0,  8,  16, 24,  32,  40,  48, 56,
                              64, 80, 96, 112, 128, 144, 160};
  static const int rates[] = {44100, 48000, 32000};
  size_t pos = 0;
  int count = 0;
  while (pos + 4 <= mp3.size()) {
    const uint8_t *h = &mp3[pos];
    if (h[0] != 0xff || (h[1] & 0xe0) != 0xe0 || (h[1] & 0x06) != 0x02)
      return -1;
    int version = (h[1] >> 3) & 3;  // 3: MPEG1, 2: MPEG2, 0: MPEG2.5
    int bitrate_index = h[2] >> 4, rate_index = (h[2] >> 2) & 3;
    if (version == 1 || bitrate_index == 0 || bitrate_index == 15 ||
        rate_index == 3)
      return -1;
    int rate = rates[rate_index] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
    int kbps = (version == 3 ? kbps1 : kbps2)[bitrate_index];
    pos += (version == 3 ? 144 : 72) * kbps * 1000 / rate + ((h[2] >> 1) & 1);
    ++count;
  }
  return pos == mp3.size() ? count : -1;
}

/// encodes with the C API
static std::vector<uint8_t> encode(lame_t lame, const std::vector<int16_t> &pcm,
                                   int channels) {
  std::vector<uint8_t> mp3;
  const int chunk = 1152;
  std::vector<uint8_t> out(2 * chunk + 7200);
  int frames = pcm.size() / channels;
  for (int i = 0; i < frames; i += chunk) {
    int n = frames - i < chunk ? frames - i : chunk;
    short *data = const_cast<short *>(&pcm[i * channels]);
    int len = channels == 2
                  ? lame_encode_buffer_interleaved(lame, data, n, out.data(),
                                                   out.size())
                  : lame_encode_buffer(lame, data, data, n, out.data(),
                                       out.size());
    if (len < 0) return {};
    mp3.insert(mp3.end(), out.begin(), out.begin() + len);
  }
  int len = lame_encode_flush(lame, out.data(), out.size());
  if (len < 0) return {};
  mp3.insert(mp3.end(), out.begin(), out.begin() + len);
  return mp3;
}

static lame_t open(int rate, int channels, vbr_mode vbr, int quality) {
  lame_t lame = lame_init();
  lame_set_in_samplerate(lame, rate);
  lame_set_num_channels(lame, channels);
  if (channels == 1) lame_set_mode(lame, MONO);
  lame_set_VBR(lame, vbr);
  lame_set_quality(lame, quality);
  // without the info tag all frames have a plain header
  lame_set_bWriteVbrTag(lame, 0);
  return lame_init_params(lame) < 0 ? nullptr : lame;
}

static void testEncode(const std::string &out_dir) {
  const int rates[] = {8000, 16000, 22050, 32000, 44100, 48000};
  const struct {
    vbr_mode mode;
    const char *name;
  } modes[] = {{vbr_off, "cbr"}, {vbr_abr, "abr"}, {vbr_rh, "vbr_old"},
               {vbr_mtrh, "vbr_new"}};
  for (int rate : rates) {
    for (int channels = 1; channels <= 2; ++channels) {
      for (auto &mode : modes) {
        for (int quality : {2, 7}) {
          std::string name = std::to_string(rate) + "_" +
                             std::to_string(channels) + "_" + mode.name + "_q" +
                             std::to_string(quality);
          lame_t lame = open(rate, channels, mode.mode, quality);
          CHECK(lame != nullptr, name);
          if (lame == nullptr) continue;
          auto pcm = sine(rate, channels, rate);  // 1 second
          auto mp3 = encode(lame, pcm, channels);
          int samples = lame_get_framesize(lame);
          int out_rate = lame_get_out_samplerate(lame);
          int frames = countFrames(mp3);
          lame_close(lame);
          CHECK(frames > 0, name);
          // about one second of audio plus the encoder delay and padding
          double seconds = (double)frames * samples / out_rate;
          CHECK(seconds >= 1.0 && seconds < 1.3, name);
          // keep some files for the decoder test
          if (rate == 44100 && quality == 7) {
            FILE *f = fopen((out_dir + "/" + name + ".mp3").c_str(), "wb");
            CHECK(f != nullptr, name);
            if (f) {
              fwrite(mp3.data(), 1, mp3.size(), f);
              fclose(f);
            }
          }
        }
      }
    }
  }
}

/// the encoders share tables and working memory: closing one keeps the others
static void testMultipleInstances() {
  std::string name = "multiple instances";
  auto pcm = sine(44100, 2, 44100);
  lame_t ref = open(44100, 2, vbr_mtrh, 5);
  auto expected = encode(ref, pcm, 2);
  lame_close(ref);

  lame_t first = open(44100, 2, vbr_mtrh, 5);
  lame_t second = open(44100, 2, vbr_mtrh, 5);
  lame_close(first);
  CHECK(encode(second, pcm, 2) == expected, name);
  lame_close(second);

  // everything was released: it must be possible to start again
  lame_t third = open(44100, 2, vbr_mtrh, 5);
  CHECK(encode(third, pcm, 2) == expected, name);
  lame_close(third);
}

static size_t received = 0;

static void testArduinoAPI() {
  std::string name = "MP3EncoderLAME";
  auto pcm = sine(16000, 1, 16000);
  liblame::MP3EncoderLAME mp3(
      [](uint8_t *, size_t len) { received += len; });
  liblame::AudioInfo info;
  // begin can be called again, with and without end()
  for (int i = 0; i < 3; ++i) {
    received = 0;
    CHECK(mp3.begin(info), name);
    int bytes = pcm.size() * sizeof(int16_t);
    CHECK(mp3.write(pcm.data(), bytes) == bytes, name);
    CHECK(received > 0, name);
    if (i == 1) mp3.end();
  }
}

int main(int argc, char **argv) {
  testEncode(argc > 1 ? argv[1] : ".");
  testMultipleInstances();
  testArduinoAPI();
  printf("%s: %d failures\n", failures == 0 ? "OK" : "FAILED", failures);
  return failures == 0 ? 0 : 1;
}
