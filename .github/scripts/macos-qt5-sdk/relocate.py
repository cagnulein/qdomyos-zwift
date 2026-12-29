"""Relocate a verified Homebrew Qt 5 bottle and its runtime libraries."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess


VERSION = "5.15.19"
BREW_PREFIX = "@@HOMEBREW_PREFIX@@"
BREW_CELLAR = "@@HOMEBREW_CELLAR@@"
MACHO_MAGIC = {b"\xcf\xfa\xed\xfe", b"\xfe\xed\xfa\xcf", b"\xca\xfe\xba\xbe",
               b"\xca\xfe\xba\xbf"}
SYSTEM_PATHS = ("/usr/lib/", "/System/Library/")
LOAD_COMMANDS = {
    "LC_LOAD_DYLIB", "LC_LOAD_WEAK_DYLIB", "LC_REEXPORT_DYLIB",
    "LC_LOAD_UPWARD_DYLIB", "LC_LAZY_LOAD_DYLIB",
}


def run(*command):
    return subprocess.check_output(command, text=True)


def machos(root):
    for path in root.rglob("*"):
        if path.is_file() and not path.is_symlink():
            with path.open("rb") as stream:
                if stream.read(4) in MACHO_MAGIC:
                    yield path


def load_commands(binary):
    command = None
    commands = set()
    for line in run("otool", "-l", binary).splitlines():
        fields = line.strip().split(maxsplit=1)
        if len(fields) != 2:
            continue
        key, value = fields
        if key == "cmd":
            command = value
        elif (key == "name" and command in LOAD_COMMANDS | {"LC_ID_DYLIB"}
              or key == "path" and command == "LC_RPATH"):
            commands.add((command, value.rsplit(" (offset ", 1)[0]))
    return sorted(commands)


def copy_libraries(kegs, sdk):
    for keg in kegs.values():
        for relative in ("include", "lib/glib-2.0/include"):
            source = keg / relative
            if source.is_dir():
                target = sdk / "dependencies" / keg.parent.name / relative
                shutil.copytree(source, target, symlinks=True, dirs_exist_ok=True)
        for source in (keg / "lib").glob("*.dylib"):
            target = sdk / "lib" / source.name
            if target.exists() or target.is_symlink():
                raise RuntimeError(f"Duplicate SDK library {target.name} from {keg}")
            if source.is_symlink():
                target.symlink_to(source.readlink().name)
            else:
                shutil.copy2(source, target)


def migrate_metadata(sdk, lock):
    prefixes = {
        f"{BREW_CELLAR}/qt@5/{VERSION}": "",
        f"{BREW_PREFIX}/opt/qt@5": "",
    }
    for name, package in lock.items():
        if name != "qt@5":
            prefixes[f"{BREW_CELLAR}/{name}/{package['version']}/lib/glib-2.0/include"] = (
                f"/dependencies/{name}/lib/glib-2.0/include")
            for base in (f"{BREW_CELLAR}/{name}/{package['version']}", f"{BREW_PREFIX}/opt/{name}"):
                prefixes[f"{base}/include"] = f"/dependencies/{name}/include"
                prefixes[f"{base}/lib"] = "/lib"

    for path in sdk.rglob("*"):
        if path.is_symlink() or not path.is_file() or path.suffix not in {".pri", ".prl", ".pc", ".cmake"}:
            continue
        original = path.read_text()
        if path.suffix == ".pc":
            prefix = "${pcfiledir}/../.."
        elif path.suffix == ".cmake":
            prefix = "${CMAKE_CURRENT_LIST_DIR}/../../.."
        else:
            prefix = "$$[QT_INSTALL_PREFIX]"
        contents = original.replace(f"{BREW_PREFIX}/opt/pkgconf/bin/pkg-config", "pkg-config")
        for old, new in prefixes.items():
            contents = contents.replace(old, prefix + new)
        if BREW_PREFIX in contents or BREW_CELLAR in contents:
            raise RuntimeError(f"Unresolved Homebrew metadata in {path}")
        if contents != original:
            path.chmod(path.stat().st_mode | 0o200)
            path.write_text(contents)


def relocate_binary(binary, lib):
    commands = load_commands(binary)
    args = []
    needs_rpath = False
    rpath = "@loader_path/" + os.path.relpath(lib, binary.parent)

    for command, path in commands:
        if command == "LC_RPATH":
            if not path.startswith("@") and not path.startswith(SYSTEM_PATHS):
                args.extend(("-delete_rpath", path))
            continue
        if path.startswith(SYSTEM_PATHS):
            continue
        if path.startswith("@rpath/"):
            relative = path.removeprefix("@rpath/")
        elif path.startswith(f"{BREW_CELLAR}/qt@5/{VERSION}/lib/"):
            relative = path.split(f"/qt@5/{VERSION}/lib/", 1)[1]
        elif path.startswith(f"{BREW_PREFIX}/opt/qt@5/lib/"):
            relative = path.removeprefix(f"{BREW_PREFIX}/opt/qt@5/lib/")
        elif path.startswith((BREW_PREFIX + "/opt/", BREW_CELLAR + "/")) and path.endswith(".dylib"):
            relative = Path(path).name
        elif path.startswith("@loader_path/"):
            if not (binary.parent / path.removeprefix("@loader_path/")).exists():
                raise RuntimeError(f"Unresolved loader path: {binary}: {path}")
            continue
        else:
            raise RuntimeError(f"Unresolved Mach-O reference: {binary}: {path}")

        # Plugin install names are never used to locate another library.
        if command != "LC_ID_DYLIB" or (lib / relative).exists():
            if not (lib / relative).exists():
                raise RuntimeError(f"Missing SDK library: {binary}: {relative}")
            new = "@rpath/" + relative
            needs_rpath |= command != "LC_ID_DYLIB"
            if path != new:
                args.extend(("-id", new) if command == "LC_ID_DYLIB" else ("-change", path, new))
        elif path.startswith((BREW_PREFIX, BREW_CELLAR)):
            args.extend(("-id", "@rpath/" + binary.name))

    if needs_rpath and ("LC_RPATH", rpath) not in commands:
        args.extend(("-add_rpath", rpath))
    if args:
        binary.chmod(binary.stat().st_mode | 0o200)
        run("install_name_tool", *args, binary)
        run("codesign", "--force", "--sign", "-", binary)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("originals", type=Path)
    parser.add_argument("work", type=Path)
    parser.add_argument("sdk", type=Path)
    args = parser.parse_args()
    args.work.mkdir()
    lock = json.loads(Path(__file__).with_name("bottles.json").read_text())

    kegs = {}
    for name, package in lock.items():
        run("tar", "-xzf", args.originals / f"{name}.tar.gz", "-C", args.work)
        kegs[name] = args.work / name / package["version"]
    qt = kegs.pop("qt@5")
    shutil.copytree(qt, args.sdk, symlinks=True, ignore=shutil.ignore_patterns(".brew"))
    copy_libraries(kegs, args.sdk)
    migrate_metadata(args.sdk, lock)

    for path in args.sdk.rglob("*"):
        if path.is_symlink():
            if path.readlink().is_absolute():
                raise RuntimeError(f"Absolute SDK symlink: {path} -> {path.readlink()}")
            if not path.resolve().is_relative_to(args.sdk.resolve()) or not path.exists():
                raise RuntimeError(f"Invalid SDK symlink: {path} -> {path.readlink()}")

    (args.sdk / "bin" / "qt.conf").write_text("[Paths]\nPrefix=..\n")
    for path in machos(args.sdk):
        relocate_binary(path, args.sdk / "lib")


if __name__ == "__main__":
    main()
