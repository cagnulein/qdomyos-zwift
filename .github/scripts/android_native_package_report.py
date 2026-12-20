"""Validate ABI layout and every ELF LOAD segment; report compressed package sizes."""
import pathlib
import shutil
import subprocess
import sys
import tempfile
import zipfile

ABIS = ("armeabi-v7a", "arm64-v8a", "x86", "x86_64")
PAGE = 16 * 1024


def report(readelf, package):
    prefix = "base/lib/" if package.suffix == ".aab" else "lib/"
    print(f"\n{package}: {package.stat().st_size:,} bytes")
    sizes = {abi: [0, 0, 0] for abi in ABIS}
    qz = set()
    extras = []
    with zipfile.ZipFile(package) as archive, tempfile.TemporaryDirectory() as work:
        elf = pathlib.Path(work) / "library.so"
        for entry in archive.infolist():
            if not entry.filename.endswith(".so"):
                continue
            if not entry.filename.startswith(prefix):
                extras.append(entry)
                continue
            abi, name = entry.filename[len(prefix):].split("/", 1)
            if abi not in sizes or "/" in name:
                raise ValueError(f"Unexpected native-library path: {entry.filename}")
            with archive.open(entry) as source, elf.open("wb") as target:
                # Stream the entry instead of loading the complete archive into memory.
                shutil.copyfileobj(source, target)
            result = subprocess.run(
                [readelf, "-lW", str(elf)], check=True, text=True, capture_output=True
            )
            loads = [line.split() for line in result.stdout.splitlines()
                     if line.lstrip().startswith("LOAD ")]
            if not loads:
                raise ValueError(f"No ELF LOAD segments: {entry.filename}")
            for segment in loads:
                offset, vaddr, alignment = int(segment[1], 16), int(segment[2], 16), int(segment[-1], 16)
                if alignment < PAGE or (offset - vaddr) % PAGE:
                    raise ValueError(f"Not 16K compatible: {entry.filename}: {' '.join(segment)}")
            totals = sizes[abi]
            totals[0] += 1
            totals[1] += entry.file_size
            totals[2] += entry.compress_size
            if name.startswith("libqdomyos-zwift"):
                qz.add(abi)
                print(f"  {entry.filename}: {entry.file_size:,} bytes raw, "
                      f"{entry.compress_size:,} compressed")
        if qz != set(ABIS):
            raise ValueError(f"Missing QZ native library for: {sorted(set(ABIS) - qz)}")
    for abi, (count, raw, compressed) in sizes.items():
        print(f"  {abi}: {count} ELF libraries, {raw:,} bytes raw, {compressed:,} compressed")
    for entry in sorted(extras, key=lambda e: e.compress_size, reverse=True):
        print(f"  Non-ABI .so entry: {entry.filename} ({entry.compress_size:,} compressed)")
    print("PASS: QZ present for all four ABIs; all packaged native LOAD segments are 16K compatible")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit("Usage: android_native_package_report.py READELF PACKAGE [PACKAGE ...]")
    for path in sys.argv[2:]:
        report(sys.argv[1], pathlib.Path(path))
