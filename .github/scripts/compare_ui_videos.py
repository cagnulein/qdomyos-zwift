#!/usr/bin/env python3
"""Compose genuine native recordings, retaining originals and preserving aspect ratio."""
import argparse
import json
from pathlib import Path
import subprocess

def duration(path):
    value = float(subprocess.check_output(["ffprobe","-v","error","-show_entries","format=duration","-of","csv=p=0",str(path)]))
    if not 0 < value <= 185:
        raise ValueError(f"Invalid native recording duration: {path}: {value}")
    return value

def compose(folder):
    before, after = folder/"before.mp4", folder/"after.mp4"
    total = max(duration(before), duration(after))
    filters = []
    for i, label in enumerate(("BEFORE", "AFTER")):
        filters.append(f"[{i}:v]setpts=PTS-STARTPTS,fps=24,scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,pad=720:1340:0:60:color=black,setsar=1,drawtext=text={label}:fontcolor=white:fontsize=30:x=(w-tw)/2:y=15,tpad=stop_mode=clone:stop_duration={total}[v{i}]")
    filters.append("[v0][v1]hstack=inputs=2[v]")
    subprocess.run(["ffmpeg","-v","error","-y","-i",str(before),"-i",str(after),"-filter_complex",";".join(filters),"-map","[v]","-t",str(total),"-c:v","libx264","-pix_fmt","yuv420p","-crf","22",str(folder/"before-after.mp4")],check=True)
    # Compare matching screenshots independently of navigation timing.
    for left in sorted(folder.glob("before-*.png")):
        right = folder / left.name.replace("before-","after-",1)
        if right.is_file():
            subprocess.run(["ffmpeg","-v","error","-y","-i",str(left),"-i",str(right),"-filter_complex","[0:v]scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,setsar=1[a];[1:v]scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,setsar=1[b];[a][b]hstack=inputs=2","-frames:v","1","-update","1",str(folder/left.name.replace("before-","comparison-",1))],check=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root",type=Path)
    args = parser.parse_args()
    report = json.loads((args.root/"results.json").read_text())
    failures = []
    for name in report["cases"]:
        try:
            compose(args.root/name)
        except Exception as exc:
            failures.append(f"{name}: {exc}")
    if failures:
        raise RuntimeError("\n".join(failures))

if __name__ == "__main__":
    main()
