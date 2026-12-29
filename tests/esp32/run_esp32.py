#!/usr/bin/env python3
"""Uploads audiotools_test to a connected ESP32 and checks the results.

Requires arduino-cli, pyserial, ffmpeg and the arduino-audio-tools library
next to this library (or indicated with --audio-tools).

WARNING: this replaces the firmware on the board.
"""
import argparse
import array
import base64
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import serial

ROOT = Path(__file__).resolve().parents[2]
SKETCH = ROOT / "tests" / "esp32" / "audiotools_test"


def upload(args):
    cmd = ["arduino-cli", "compile", "--upload", "-p", args.port,
           "-b", args.fqbn, "--library", str(args.library),
           "--library", str(args.audio_tools), str(SKETCH)]
    print("$", " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True)


def read_output(port):
    """resets the board and collects the output until DONE"""
    lines = []
    with serial.Serial(port, 115200, timeout=1) as device:
        device.dtr = False
        device.rts = True  # reset
        time.sleep(0.2)
        device.reset_input_buffer()
        device.rts = False
        end = time.time() + 180
        while time.time() < end:
            line = device.readline().decode(errors="replace").strip()
            if not line:
                continue
            lines.append(line)
            if not line.startswith("B64 "):
                print(line, flush=True)
            if line == "DONE":
                return lines
            if "Guru Meditation" in line or "stack overflow" in line.lower():
                time.sleep(1)
                print(device.read(4000).decode(errors="replace"))
                sys.exit("FAILED: the board crashed")
    sys.exit("FAILED: timeout")


def check_mp3(name, data, rate, channels, seconds):
    """decodes with ffmpeg and checks the level and frequency of the sine"""
    with tempfile.TemporaryDirectory() as tmp:
        file = Path(tmp) / f"{name}.mp3"
        file.write_bytes(data)
        pcm = subprocess.run(
            ["ffmpeg", "-v", "error", "-i", str(file), "-ac", "1",
             "-f", "s16le", "-"], check=True, stdout=subprocess.PIPE).stdout
    samples = array.array("h", pcm)
    duration = len(samples) / rate
    # ignore the start up and the incomplete end
    part = samples[rate // 4: rate * (seconds - 1)]
    rms = (sum(s * s for s in part) / len(part)) ** 0.5
    crossings = sum(1 for a, b in zip(part, part[1:]) if a < 0 <= b)
    frequency = crossings * rate / len(part)
    print(f"{name}: decoded {duration:.2f} s, rms {rms:.0f}, "
          f"frequency {frequency:.1f} Hz")
    assert seconds - 0.3 < duration < seconds + 0.3, "duration"
    assert 6000 < rms < 7800, "level"
    assert 435 < frequency < 445, "frequency"


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--fqbn", default="esp32:esp32:esp32:PSRAM=enabled")
    parser.add_argument("--library", type=Path, default=ROOT,
                        help="version of this library to test")
    parser.add_argument("--audio-tools", type=Path,
                        default=ROOT.parent / "arduino-audio-tools")
    args = parser.parse_args()

    upload(args)
    lines = read_output(args.port)

    mp3, current, results = {}, bytearray(), []
    for line in lines:
        if line.startswith("B64 "):
            current += base64.b64decode(line[4:])
        elif line.startswith("RESULT "):
            results.append(line)
        elif line.startswith("END "):
            if current:
                mp3[line[4:]] = bytes(current)
            current = bytearray()

    assert len(results) == 5 and not any("FAILED" in r for r in results)
    check_mp3("mono16k", mp3["mono16k"], 16000, 1, 3)
    check_mp3("stereo44k", mp3["stereo44k"], 44100, 2, 3)
    for result in results:
        values = dict(re.findall(r"(\w+)=(-?\d+)", result))
        name = result.split()[1]
        factor = int(values["audio_ms"]) / max(int(values["encode_ms"]), 1)
        print(f"{name}: {factor:.2f} x real time")
        assert values["overflow"] == "0", "output buffer too small"
    repeats = [dict(re.findall(r"(\w+)=(-?\d+)", r)) for r in results[2:]]
    assert int(repeats[-1]["leak_heap"]) < 100, "memory leak"
    quality = {line.split()[1]: int(line.rsplit("=", 1)[1])
               for line in lines if line.startswith("QUALITY ")}
    assert quality["0"] > 1.07 * quality["9"], "the quality setting has no effect"
    modes = [line for line in lines if line.startswith("MODE ")]
    assert len(modes) == 4 and all("errors=0" in m for m in modes), "modes"
    print("device test passed")


if __name__ == "__main__":
    main()
