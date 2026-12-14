"""Download the frozen Homebrew bottles and corresponding source inputs."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import file_digest
import json
from pathlib import Path
import subprocess
import tarfile


def curl(url, *args):
    return subprocess.check_output([
        "curl", "--fail", "--silent", "--show-error", "--location",
        "--retry", "3", "--connect-timeout", "20", "--max-time", "300", *args, url,
    ])


def download(urls, checksum, destination, *args):
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        with destination.open("rb") as stream:
            if file_digest(stream, "sha256").hexdigest() == checksum:
                return

    temporary = destination.with_suffix(destination.suffix + ".part")
    for url in urls:
        try:
            curl(url, "--output", str(temporary), *args)
        except subprocess.CalledProcessError:
            continue
        with temporary.open("rb") as stream:
            actual = file_digest(stream, "sha256").hexdigest()
        if actual != checksum:
            raise RuntimeError(f"SHA256 mismatch for {url}: {actual}")
        temporary.replace(destination)
        return
    raise RuntimeError(f"Could not download {destination.name} from {urls}")


def acquire_package(output, arch, name, package):
    registry = f"homebrew/core/{name.replace('@', '/')}"
    checksum = package["bottles"][arch]["sha256"]
    bottle = output / "originals" / f"{name}.tar.gz"
    if not bottle.exists():
        token = json.loads(curl(f"https://ghcr.io/token?scope=repository:{registry}:pull"))["token"]
        download([f"https://ghcr.io/v2/{registry}/blobs/sha256:{checksum}"],
                 checksum, bottle, "-H", f"Authorization: Bearer {token}")
    with bottle.open("rb") as stream:
        if file_digest(stream, "sha256").hexdigest() != checksum:
            raise RuntimeError(f"SHA256 mismatch for {bottle}")

    keg = f"{name}/{package['version']}"
    formula_path = f"{keg}/.brew/{name}.rb"
    formula_output = output / "originals" / "formulas" / f"{name}.rb"
    formula_output.parent.mkdir(parents=True, exist_ok=True)
    licenses = output / "licenses" / name
    licenses.mkdir(parents=True, exist_ok=True)
    with tarfile.open(bottle, "r:gz") as archive:
        formula_output.write_bytes(archive.extractfile(formula_path).read())
        for entry in archive:
            basename = Path(entry.name).name
            if (entry.isfile() and entry.name.startswith(keg + "/")
                    and basename.upper().startswith(("LICENSE", "COPYING", "COPYRIGHT", "NOTICE"))):
                destination = licenses / entry.name.removeprefix(keg + "/")
                destination.parent.mkdir(parents=True, exist_ok=True)
                destination.write_bytes(archive.extractfile(entry).read())
    print(f"Verified {arch} bottle for {name} {package['version']}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arch", choices=("arm64", "x86_64"))
    parser.add_argument("output", type=Path)
    parser.add_argument("--sources-only", action="store_true")
    args = parser.parse_args()
    lock = json.loads(Path(__file__).with_name("bottles.json").read_text())
    if not args.sources_only:
        with ThreadPoolExecutor(max_workers=8) as pool:
            jobs = [
                pool.submit(acquire_package, args.output, args.arch, name, package)
                for name, package in lock.items()
            ]
            for job in jobs:
                job.result()
    else:
        sources = json.loads(Path(__file__).with_name("sources.json").read_text())
        with ThreadPoolExecutor(max_workers=8) as pool:
            jobs = [
                pool.submit(download, entry["urls"], entry["sha256"],
                            args.output / "sources" / name / entry["file"])
                for name, entries in sources.items() for entry in entries
            ]
            for job in jobs:
                job.result()


if __name__ == "__main__":
    main()
