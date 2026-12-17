"""Read and write zstd-compressed SDK archives without external tools."""

import argparse
from pathlib import Path
import tarfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("create", "extract"))
    parser.add_argument("archive", type=Path)
    parser.add_argument("directory", type=Path)
    parser.add_argument("entries", nargs="*")
    args = parser.parse_args()
    if args.operation == "create":
        with tarfile.open(args.archive, "w:zst") as archive:
            for name in args.entries:
                archive.add(args.directory / name, arcname=name)
    else:
        with tarfile.open(args.archive, "r:zst") as archive:
            archive.extractall(args.directory, filter="data")


if __name__ == "__main__":
    main()
