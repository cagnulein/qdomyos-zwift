#!/usr/bin/env python3
"""Align genuine native recordings at named checkpoints and preserve originals."""
import argparse
import json
import math
from pathlib import Path
import shutil
import subprocess
import tempfile

from android_ui_test import valid_name

FPS = 24
PR_LIMIT = 10_000_000

def duration(path):
    value = float(subprocess.check_output(["ffprobe","-v","error","-show_entries","format=duration","-of","csv=p=0",str(path)]))
    if not 0 < value <= 185:
        raise ValueError(f"Invalid native recording duration: {path}: {value}")
    return value

def checkpoint_frames(checkpoints, seconds):
    """Use a frame just after each screenshot's estimated capture timestamp."""
    end = math.floor(seconds * FPS)
    if not checkpoints or end <= 0:
        raise ValueError("Missing recording checkpoints")
    frames = []
    previous = 0
    for point in checkpoints:
        name, timestamp = point["name"], point["seconds"]
        if not valid_name(name) or name in [n for n, _ in frames]:
            raise ValueError("Invalid or duplicate checkpoint name")
        if not isinstance(timestamp, (int, float)) or not math.isfinite(timestamp):
            raise ValueError("Invalid checkpoint timestamp")
        frame = math.ceil(timestamp * FPS) + 1
        if timestamp <= 0 or not previous < frame < end:
            raise ValueError(f"Checkpoint {name} is outside or unordered in recording")
        frames.append((name, frame))
        previous = frame
    return frames, end

def plan_segments(before, after, before_seconds, after_seconds):
    left, left_end = checkpoint_frames(before, before_seconds)
    right, right_end = checkpoint_frames(after, after_seconds)
    if [n for n, _ in left] != [n for n, _ in right]:
        raise ValueError("Before/after checkpoints differ; refusing to imply synchronization")
    segments = []
    starts = [0, 0]
    for (name, a), (_, b) in zip(left + [("end", left_end)], right + [("end", right_end)]):
        ends = [a, b]
        lengths = [ends[i] - starts[i] for i in range(2)]
        segments.append({"label": name, "starts": starts, "ends": ends,
                         "frames": max(lengths), "padding": [max(lengths) - n for n in lengths]})
        starts = ends
    return segments

def ffmpeg(*args):
    subprocess.run(["ffmpeg","-v","error","-y","-filter_complex_threads","1",*map(str,args)],check=True)

def pair_screenshots(folder):
    for left in sorted(folder.glob("before-*.png")):
        right = folder / left.name.replace("before-","after-",1)
        if right.is_file():
            ffmpeg("-i",left,"-i",right,"-filter_complex",
                   "[0:v]scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,setsar=1[a];[1:v]scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,setsar=1[b];[a][b]hstack=inputs=2",
                   "-frames:v","1","-update","1",folder/left.name.replace("before-","comparison-",1))

def make_pr_preview(source, destination):
    # Keep the high-quality comparison. A second copy is sized for PR attachments.
    if source.stat().st_size < PR_LIMIT:
        shutil.copyfile(source, destination)
        return
    seconds = float(subprocess.check_output(["ffprobe","-v","error","-show_entries","format=duration","-of","csv=p=0",str(source)]))
    if not math.isfinite(seconds) or seconds <= 0:
        raise ValueError("Invalid comparison duration")
    with tempfile.TemporaryDirectory() as temp:
        bitrate = max(80_000, int(8 * 8_500_000 / seconds))
        for _ in range(2):
            common = ["-i",source,"-vf","scale=960:-2","-c:v","libx264","-pix_fmt","yuv420p","-b:v",str(bitrate),
                      "-an","-passlogfile",str(Path(temp)/"preview")]
            ffmpeg(*common,"-pass","1","-f","null","/dev/null")
            ffmpeg(*common,"-pass","2","-movflags","+faststart",destination)
            if destination.stat().st_size < PR_LIMIT:
                return
            bitrate = int(bitrate * 0.75)
    destination.unlink(missing_ok=True)
    raise RuntimeError("Could not encode PR preview under 10 MB; original retained")

def compose(folder):
    # Even on scenario failure keep any matching real screenshots.
    pair_screenshots(folder)
    before, after = folder/"before.mp4", folder/"after.mp4"
    checkpoints = [json.loads((folder/f"{v}-checkpoints.json").read_text()) for v in ("before","after")]
    segments = plan_segments(*checkpoints, duration(before), duration(after))
    (folder/"alignment.json").write_text(json.dumps({"fps": FPS, "segments": segments}, indent=2))
    filters = []
    count = len(segments)
    for side in range(2):
        # Normalize the originals once; trim by frame number and pad only with real final frames.
        labels = "".join(f"[s{side}_{j}]" for j in range(count))
        filters.append(f"[{side}:v]setpts=PTS-STARTPTS,fps={FPS},scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,setsar=1,split={count}{labels}")
    for j, segment in enumerate(segments):
        for side, variant in enumerate(("BEFORE", "AFTER")):
            start, end = segment["starts"][side], segment["ends"][side]
            label = f"{variant} - {segment['label']}"
            filters.append(f"[s{side}_{j}]trim=start_frame={start}:end_frame={end},setpts=PTS-STARTPTS,tpad=stop_mode=clone:stop={segment['padding'][side]},pad=720:1340:0:60:color=black,drawtext=text='{label}':fontcolor=white:fontsize=24:x=(w-tw)/2:y=15[v{side}_{j}]")
        filters.append(f"[v0_{j}][v1_{j}]hstack=inputs=2:shortest=1[p{j}]")
    filters.append("".join(f"[p{j}]" for j in range(count))+f"concat=n={count}:v=1:a=0[v]")
    output = folder/"before-after.mp4"
    ffmpeg("-i",before,"-i",after,"-filter_complex",";".join(filters),"-map","[v]","-c:v","libx264","-pix_fmt","yuv420p","-crf","22","-movflags","+faststart",output)
    # Check that composition did not truncate any segment.
    expected = sum(s["frames"] for s in segments) / FPS
    actual = float(subprocess.check_output(["ffprobe","-v","error","-show_entries","format=duration","-of","csv=p=0",str(output)]))
    if abs(expected - actual) > 2 / FPS:
        raise RuntimeError(f"Comparison duration {actual}, expected {expected}")
    make_pr_preview(output, folder/"before-after-pr.mp4")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root",type=Path)
    args = parser.parse_args()
    report = json.loads((args.root/"results.json").read_text())
    failures = []
    for name in report["cases"]:
        try:
            if not valid_name(name):
                raise ValueError("Invalid case name")
            compose(args.root/name)
        except Exception as exc:
            failures.append(f"{name}: {exc}")
    if failures:
        raise RuntimeError("\n".join(failures))

if __name__ == "__main__":
    main()
