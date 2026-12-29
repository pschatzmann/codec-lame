#!/usr/bin/env python3
"""Builds the Arduino library sources (src/liblame) from the upstream LAME release.

Steps:
  1. download the LAME release into original/ (ignored by git), if missing
  2. copy the libmp3lame sources into a staging directory, adjust the
     include paths, so that they compile without any special include settings,
     and replace double with float
  3. apply tools/patches/arduino.patch (the microcontroller specific changes)
  4. replace the generated files in src/liblame

The files listed in ARDUINO_FILES are maintained by hand and never touched.

Usage:
  tools/build_library.py               build src/liblame
  tools/build_library.py --check       fail if src/liblame is out of date
  tools/build_library.py --save-patch  write the changes which were made in
                                       src/liblame back to the patch file
"""
import argparse
import hashlib
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
from pathlib import Path

VERSION = "4.1"
SHA256 = "9e429838b6f7d222c1c8b13aba22adf51a3dbb5e85ef835a1a9dc3d17967bb11"
URL = ("https://downloads.sourceforge.net/project/lame/lame/"
       f"{VERSION}/lame-{VERSION}.tar.gz")

ROOT = Path(__file__).resolve().parent.parent
ORIGINAL = ROOT / "original"
UPSTREAM = ORIGINAL / f"lame-{VERSION}"
TARGET = ROOT / "src" / "liblame"
PATCH = ROOT / "tools" / "patches" / "arduino.patch"

# upstream files which are not used: decoding requires libmpg123
EXCLUDED_FILES = {"mpglib_interface.c"}

# upstream files which are also provided in the root of the library
LICENSE_FILES = ("COPYING", "LICENSE")

# files in src/liblame which do not come from upstream
ARDUINO_FILES = {"config.h", "log.h", "log.c", "stackhack.h"}


def download():
    """Provides the unpacked upstream release in original/"""
    archive = ORIGINAL / f"lame-{VERSION}.tar.gz"
    if not archive.exists():
        ORIGINAL.mkdir(exist_ok=True)
        print(f"downloading {URL}")
        urllib.request.urlretrieve(URL, archive)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != SHA256:
        sys.exit(f"{archive}: unexpected sha256 {digest}")
    if not UPSTREAM.exists():
        with tarfile.open(archive) as tar:
            tar.extractall(ORIGINAL, filter="data")


def upstream_files():
    """Maps the file names relative to src/liblame to the upstream files"""
    lib = UPSTREAM / "libmp3lame"
    result = {}
    for directory, prefix in ((lib, ""), (lib / "vector", "vector/")):
        for path in sorted(directory.iterdir()):
            if path.suffix in (".c", ".h") and path.name not in EXCLUDED_FILES:
                result[prefix + path.name] = path
    result["lame.h"] = UPSTREAM / "include" / "lame.h"
    result["COPYING"] = UPSTREAM / "COPYING"
    result["LICENSE"] = UPSTREAM / "LICENSE"
    return result


def fix_includes(name, text, names):
    """Arduino only puts src/ on the include path: make includes relative"""

    def replace(match):
        directive, header = match.group(1), match.group(2)
        if header not in names:
            return match.group(0)
        if name.startswith("vector/") and f"vector/{header}" not in names:
            header = "../" + header
        return f'{directive}"{header}"'

    return re.sub(r'^([ \t]*#[ \t]*include[ \t]*)[<"]([^>"]+)[>"]', replace,
                  text, flags=re.MULTILINE)


def use_config(text):
    """config.h is always available and tested before other headers include it"""
    return re.sub(r'#[ \t]*ifdef HAVE_CONFIG_H\n#[ \t]*include [<"]config\.h[>"]\n#[ \t]*endif\n',
                  '#include "config.h"\n', text)


# comments and literals are matched first, so that they are not changed
NOT_CODE = re.compile(r'''(/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')''', re.DOTALL)
MATH_CALL = re.compile(r"(?<![\w.>])(pow|log|log10|exp|sqrt|sin|cos|atan|floor|ceil|fabs)\s*\(")


def use_float(text):
    """double is emulated in software on microcontrollers with a single
    precision FPU (e.g. ESP32), which is far too slow: use float everywhere"""
    parts = NOT_CODE.split(text)
    for i in range(0, len(parts), 2):
        code = re.sub(r"\b(long\s+)?double\b", "float", parts[i])
        parts[i] = MATH_CALL.sub(r"\1f(", code)
    return "".join(parts)


def stage(directory):
    """Writes the unpatched upstream files into the indicated directory"""
    files = upstream_files()
    names = set(files) | ARDUINO_FILES
    for name, source in files.items():
        data = source.read_bytes().replace(b"\r\n", b"\n")
        text = data.decode("latin-1")
        if name.endswith((".c", ".h")):
            text = fix_includes(name, use_float(use_config(text)), names)
        target = directory / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(text.encode("latin-1"))


def apply_patch(directory):
    result = subprocess.run(
        ["patch", "-p1", "--no-backup-if-mismatch", "--fuzz=0",
         "-d", str(directory), "-i", str(PATCH)])
    if result.returncode != 0:
        sys.exit("the patch does not apply: src/liblame was not changed")


def generate(directory):
    stage(directory)
    if PATCH.exists():
        apply_patch(directory)


def relative_files(directory):
    return {p.relative_to(directory).as_posix()
            for p in directory.rglob("*") if p.is_file()}


def is_generated(name):
    """True for the files in src/liblame which are owned by this script"""
    if name in ARDUINO_FILES:
        return False
    return name.endswith((".c", ".h")) or name in LICENSE_FILES


def build(directory):
    new = relative_files(directory)
    for name in relative_files(TARGET):
        if is_generated(name) and name not in new:
            print(f"removing obsolete {name}")
            (TARGET / name).unlink()
    for name in sorted(new):
        target = TARGET / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(directory / name, target)
    # Arduino expects the license in the root of the library
    for name in LICENSE_FILES:
        shutil.copyfile(directory / name, ROOT / name)
    print(f"generated {len(new)} files from LAME {VERSION} in {TARGET}")


def check(directory):
    new = relative_files(directory)
    old = {n for n in relative_files(TARGET) if is_generated(n)}
    different = sorted(new ^ old)
    different += sorted(n for n in new & old
                        if (directory / n).read_bytes() != (TARGET / n).read_bytes())
    different += [f"{n} (root)" for n in LICENSE_FILES
                  if not (ROOT / n).exists()
                  or (ROOT / n).read_bytes() != (directory / n).read_bytes()]
    if different:
        sys.exit("src/liblame is out of date: " + ", ".join(different))
    print("src/liblame is up to date")


def save_patch(directory):
    """Stores the differences between the upstream files and src/liblame"""
    stage(directory)
    chunks = []
    for name in sorted(relative_files(directory)):
        current = TARGET / name
        if not current.exists():
            sys.exit(f"{current} is missing: run the build first")
        result = subprocess.run(
            ["diff", "-u", "--label", f"a/{name}", "--label", f"b/{name}",
             str(directory / name), str(current)], stdout=subprocess.PIPE)
        if result.returncode > 1:
            sys.exit(f"diff failed for {name}")
        chunks.append(result.stdout)
    PATCH.parent.mkdir(exist_ok=True)
    PATCH.write_bytes(b"".join(chunks))
    print(f"wrote {PATCH}")


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--check", action="store_true")
    group.add_argument("--save-patch", action="store_true")
    args = parser.parse_args()

    download()
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        if args.save_patch:
            save_patch(directory)
            return
        generate(directory)
        if args.check:
            check(directory)
        else:
            build(directory)


if __name__ == "__main__":
    main()
