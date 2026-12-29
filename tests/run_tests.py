#!/usr/bin/env python3
"""Runs all tests:
  - src/liblame is in line with tools/build_library.py
  - the encoder tests on the desktop (with address sanitizer)
  - the produced files can be decoded by ffmpeg (skipped without ffmpeg)
  - the sketch compiles for ESP32 and Pico boards (skipped without arduino-cli
    and the cores)
"""
import array
import shutil
import subprocess
import sys
from pathlib import Path

TESTS = Path(__file__).resolve().parent
ROOT = TESTS.parent
BUILD = TESTS / "build"


def run(*cmd, **kwargs):
    print("$", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], check=True, **kwargs)


def test_sources():
    run(sys.executable, ROOT / "tools" / "build_library.py", "--check")


def test_desktop():
    run("cmake", "-S", TESTS, "-B", BUILD, "-DSANITIZE=ON",
        stdout=subprocess.DEVNULL)
    run("cmake", "--build", BUILD, "--parallel", stdout=subprocess.DEVNULL)
    for old in BUILD.glob("*.mp3"):
        old.unlink()
    run(BUILD / "test_encoder", BUILD)
    run(BUILD / "test_psram")


def test_decode():
    if not shutil.which("ffmpeg"):
        print("SKIPPED: ffmpeg is not installed")
        return
    files = sorted(BUILD.glob("*.mp3"))
    assert files, "no mp3 files"
    for file in files:
        pcm = run("ffmpeg", "-v", "error", "-xerror", "-i", file, "-ac", "1",
                  "-f", "s16le", "-", stdout=subprocess.PIPE).stdout
        samples = array.array("h", pcm)
        # the input is a sine with an amplitude of 10000 (rms 7071); stereo
        # files mix two different sines, which gives an rms of 5000
        rms = (sum(s * s for s in samples) / len(samples)) ** 0.5
        expected = 7071 if "_1_" in file.name else 5000
        assert 0.85 * expected < rms < 1.1 * expected, f"{file.name}: rms {rms}"


# board name, core and fully qualified board name
BOARDS = [
    ("ESP32 with PSRAM", "esp32:esp32", "esp32:esp32:esp32:PSRAM=enabled"),
    ("ESP32-S3 with PSRAM", "esp32:esp32", "esp32:esp32:esp32s3:PSRAM=opi"),
    ("Raspberry Pi Pico", "rp2040:rp2040", "rp2040:rp2040:rpipico"),
    ("RP2350 with PSRAM", "rp2040:rp2040",
     "rp2040:rp2040:generic_rp2350:psramcs=GPIO0,psram=8mb"),
]


def test_boards():
    if not shutil.which("arduino-cli"):
        print("SKIPPED: arduino-cli is not installed")
        return
    cores = subprocess.run(["arduino-cli", "core", "list"],
                           capture_output=True, text=True).stdout
    for name, core, fqbn in BOARDS:
        if core not in cores:
            print(f"SKIPPED {name}: the {core} core is not installed")
            continue
        print(f"--- {name}")
        run("arduino-cli", "compile", "-b", fqbn, "--library", ROOT,
            ROOT / "examples" / "encode")


def main():
    for test in (test_sources, test_desktop, test_decode, test_boards):
        print(f"=== {test.__name__}", flush=True)
        test()
    print("all tests passed")


if __name__ == "__main__":
    main()
