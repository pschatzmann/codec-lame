# MP3 Encoding with LAME

[![Arduino Library](https://img.shields.io/badge/Arduino-Library-blue.svg)](https://www.arduino.cc/reference/en/libraries/)
[![IDF Component](https://img.shields.io/badge/IDF-Component-blue.svg)](https://github.com/pschatzmann/codec-lame)
[![CMake](https://img.shields.io/badge/CMake-Supported-blue.svg)](https://cmake.org/)

[LAME](https://lame.sourceforge.io/about.php) is a open source implementation of a MP3 encoder.
This project just reorganized the code to follow Arduino Library conventions, so that you can use it in Arduino and PlatformIO. 

I have also added a simple Arduino style C++ API which allows to output the resulting MP3 via to a Arduino Stream or to receive it via a callback. 

### API
Here is an example Arduino sketch for encoding PCM data into MP3:

```C++
#include "MP3EncoderLAME.h"
#include <stdlib.h>  // for rand

using namespace liblame;

void dataCallback(uint8_t *mp3_data, size_t len) {
    Serial.print("mp3 generated with ");
    Serial.print(len);
    Serial.println(" bytes");
}

MP3EncoderLAME mp3(dataCallback);
AudioInfo info;
int16_t buffer[512];

void setup() {
    Serial.begin(115200);

    info.channels = 1;
    info.sample_rate = 44100;
    mp3.begin(info);

    Serial.println("writing...");

}

void loop() {
    Serial.println("writing 512 samples of random data");
    for (int j=0;j<512;j++){
        buffer[j] = (rand() % 100) - 50;         
    }
    mp3.write(buffer, 512*sizeof(int16_t));
}

```

### Installation

In Arduino, you can download the library as zip and call include Library -> zip library. Or you can git clone this project into the Arduino libraries folder e.g. with

```bash
cd  ~/Documents/Arduino/libraries
git clone https://github.com/pschatzmann/codec-lame.git
```

This project can also be built and executed on your desktop with cmake:

```bash
cd codec-lame
mkdir build
cd build
cmake ..
make
```

### Memory, Stack and Performance

The following values were measured on an ESP32-D0WD (240 MHz) with PSRAM, using arduino-esp32 4.0.0 and LAME quality 7.

#### Memory

The encoder needs about **374 KB** of heap (internal RAM and PSRAM together) for mono and stereo and for all bitrate modes. Its biggest parts are the encoder state (135 KB), the ReplayGain data (85 KB), the quantization tables (68 KB) and the 32 KB which replace big local variables. In addition, buffers are allocated which grow with the number of samples that you pass in one call.

On the ESP32 and on RP2350 boards, allocations above 1024 bytes use PSRAM if it is available and activated in the board settings. PSRAM is slower than the internal RAM.

| Board | Works? |
|---|---|
| ESP32 with PSRAM | yes |
| ESP32 without PSRAM | no |
| RP2040 (Pico, 264 KB RAM) | no: not enough RAM |
| RP2350 (Pico 2) | not tested on hardware |

#### Stack

The encoder needs about **4.8 KB** of stack, in all bitrate modes and at all quality levels, including `lame_encode_flush()`. It therefore works in the Arduino loop task of the ESP32 with its default of 8 KB: you do not need `SET_LOOP_TASK_STACK_SIZE`. In the test sketch, with arduino-audio-tools, 1.8 KB of the loop stack remained free. If your own code needs a lot of stack, increase it.

This is possible because big local variables are kept on the heap (see `USE_STACK_HACK` in [config.h](src/liblame/config.h)). This memory is shared, so **do not run two encoders at the same time** in different tasks or cores.

#### Performance

Speed as a multiple of real time (values below 1.0 are too slow for live encoding), measured with a sine wave mixed with noise, at the default quality 7:

| Mode | 16 kHz mono | 44.1 kHz stereo |
|---|---|---|
| VBR (default) | 2.7 | 0.75 |
| CBR | 3.0 | 0.72 |
| ABR | 2.6 | 0.72 |
| Old VBR (`vbr_rh`) | 1.6 | 0.50 |

The quality has an influence as well (44.1 kHz stereo; 0 is the best quality, 9 the worst):

| Mode | 0 | 2 | 5 | 9 |
|---|---|---|---|---|
| VBR (default) | 0.67 | 0.67 | 0.69 | 0.75 |
| CBR | 0.44 | 0.44 | 0.52 | 0.72 |
| ABR | 0.51 | 0.51 | 0.58 | 0.72 |
| Old VBR (`vbr_rh`) | 0.14 | 0.36 | 0.51 | 0.51 |

So on this board **44.1 kHz stereo can not be encoded in real time**. A pure sine wave is a bit faster (0.78).

### Settings

The code was adjusted for microcontrollers: big arrays were moved from the stack and from static memory to the heap. You can change the following settings in [config.h](src/liblame/config.h) or with compiler defines:

| Setting | Default | Description |
|---|---|---|
| `LAME_OPTIMIZE_O2` | 1 | compiles the encoder with `-O2` instead of the `-Os` of Arduino: about 5% faster, about 15 KB more program memory |
| `ESP_PSRAM_ENABLE_LIMIT` | 1024 | allocations above this size use PSRAM; 0 deactivates the use of PSRAM |
| `USE_STACK_HACK` | 1 | keeps big local variables on the heap instead of the stack |
| `STACKHACK_SIZE` | 32 KB | memory which is reserved for these variables |
| `USE_FAST_LOG` | 1 | uses a fast logarithm approximation |
| `USE_FAST_LOG_CONST` | 1 | uses a precalculated table for it, which ends up in flash memory |
| `USE_LOGGING_HACK` | 1 | logging without variable argument functions |
| `USE_DEBUG` | 0 | prints debug messages |
| `USE_DEBUG_ALLOC` | 0 | prints the memory allocations |

### Updating LAME

The files in [src/liblame](src/liblame) are generated from the upstream release (currently LAME 4.1) by

```bash
tools/build_library.py
```

This downloads the release into `original/` and applies [tools/patches/arduino.patch](tools/patches/arduino.patch). Only `config.h`, `log.h`, `log.c` and `stackhack.h` are maintained by hand. If you change one of the generated files, record it in the patch with `tools/build_library.py --save-patch`.

### Tests

```bash
tests/run_tests.py
```

With an ESP32 with PSRAM connected, you can also run a test which uses [arduino-audio-tools](https://github.com/pschatzmann/arduino-audio-tools). It replaces the firmware on the board:

```bash
tests/esp32/run_esp32.py --port /dev/ttyUSB0
```

### Documentation

- The [Class Documentation can be found here](https://pschatzmann.github.io/codec-lame/html/annotated.html)
- You can also find some [more information in my dedicated Blog](https://www.pschatzmann.ch/home/2021/08/10/an-mp3-encoder-for-arduino/).
- I also suggest that you have a look at [my overview Blog](https://www.pschatzmann.ch/home/2021/08/13/audio-decoders-for-microcontrollers/)

I recommend to use this library together with my [Arduino Audio Tools](https://github.com/pschatzmann/arduino-audio-tools). 
This is just one of many __codecs__ that I have collected so far: Further details can be found in the [Encoding and Decoding Wiki](https://github.com/pschatzmann/arduino-audio-tools/wiki/Encoding-and-Decoding-of-Audio) of the Audio Tools.

## License

LAME and this port, including the Arduino API, are distributed under the LGPL, version 2 or later: see [COPYING](COPYING) and [LICENSE](LICENSE). The authors are listed in [AUTHORS.md](AUTHORS.md).
