"""Close over Qt's third-party dylibs and reject external bundle dependencies."""

import argparse
from pathlib import Path
import shutil

from relocate import LOAD_COMMANDS, SYSTEM_PATHS, load_commands, machos, run


def inside(path, root):
    return path.resolve().is_relative_to(root) and path.exists()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("sdk", type=Path)
    args = parser.parse_args()
    app = args.app.resolve()
    sdk = args.sdk.resolve()
    frameworks = app / "Contents" / "Frameworks"
    executables = app / "Contents" / "MacOS"

    pending = list(machos(app))
    checked = set(pending)
    for binary in pending:
        changes = []
        needs_frameworks = False
        commands = load_commands(binary)
        for command, path in commands:
            if command == "LC_RPATH":
                path_root = path.replace("@loader_path", str(binary.parent))
                path_root = path_root.replace("@executable_path", str(executables))
                if not inside(Path(path_root), app):
                    changes.extend(("-delete_rpath", path))
                continue
            if command == "LC_ID_DYLIB":
                if path.startswith(str(sdk) + "/lib/"):
                    changes.extend(("-id", "@rpath/" + path.removeprefix(str(sdk) + "/lib/")))
                elif not path.startswith("@"):
                    raise RuntimeError(f"External install name in {binary}: {path}")
                continue
            if command not in LOAD_COMMANDS or path.startswith(SYSTEM_PATHS):
                continue
            if path.startswith(("@loader_path/", "@executable_path/")):
                resolved = path.replace("@loader_path", str(binary.parent))
                resolved = resolved.replace("@executable_path", str(executables))
                if inside(Path(resolved), app):
                    continue
                raise RuntimeError(f"External relative dependency in {binary}: {path}")
            if path.startswith("@rpath/"):
                relative = path.removeprefix("@rpath/")
            elif path.startswith(str(sdk / "lib") + "/"):
                relative = path.removeprefix(str(sdk / "lib") + "/")
                changes.extend(("-change", path, "@rpath/" + relative))
            else:
                raise RuntimeError(f"External dependency in {binary}: {path}")

            target = frameworks / relative
            if not inside(target, app):
                source = sdk / "lib" / relative
                if Path(relative).name != relative or not relative.endswith(".dylib") or not inside(source, sdk):
                    raise RuntimeError(f"Missing packaged framework or dylib in {binary}: {path}")
                shutil.copyfile(source, target)
                if target not in checked:
                    pending.append(target)
                    checked.add(target)
            needs_frameworks = True

        rpath = "@executable_path/../Frameworks"
        if needs_frameworks and ("LC_RPATH", rpath) not in commands:
            changes.extend(("-add_rpath", rpath))
        if changes:
            binary.chmod(binary.stat().st_mode | 0o200)
            run("install_name_tool", *changes, binary)


if __name__ == "__main__":
    main()
