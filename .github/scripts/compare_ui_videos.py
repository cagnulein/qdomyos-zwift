#!/usr/bin/env python3
"""Align genuine native recordings at named checkpoints and preserve originals."""
import argparse
import json
import math
import operator
from pathlib import Path
import shutil
import subprocess
import tempfile

from android_ui_test import valid_name

FPS = 24
PR_LIMIT = 10_000_000
THUMBNAIL = (48, 84)
MAX_MATCH_ERROR = 6.0

def duration(path):
    value = float(subprocess.check_output(["ffprobe","-v","error","-show_entries","format=duration","-of","csv=p=0",str(path)]))
    if not 0 < value <= 185:
        raise ValueError(f"Invalid native recording duration: {path}: {value}")
    return value

def validate_checkpoints(checkpoints):
    if not checkpoints:
        raise ValueError("Missing recording checkpoints")
    names = set()
    previous = 0
    for point in checkpoints:
        name, timestamp = point["name"], point["seconds"]
        if not valid_name(name) or name in names:
            raise ValueError("Invalid or duplicate checkpoint name")
        if not isinstance(timestamp, (int, float)) or not math.isfinite(timestamp) or timestamp <= previous:
            raise ValueError("Invalid or unordered checkpoint timestamp")
        names.add(name)
        previous = timestamp

def thumbnails(path, video):
    width, height = THUMBNAIL
    scale = f"scale={width}:{height}:flags=area"
    filters = f"setpts=PTS-STARTPTS,fps={FPS},{scale}" if video else scale
    command = ["ffmpeg", "-v", "error", "-threads", "2", "-i", str(path),
               "-map", "0:v:0", "-vf", filters, "-pix_fmt", "rgb24"]
    if not video:
        command += ["-frames:v", "1"]
    raw = subprocess.check_output(command + ["-f", "rawvideo", "-"])
    size = width * height * 3
    if not raw or len(raw) % size:
        raise ValueError(f"No valid decoded frames in {path}")
    return [raw[i:i+size] for i in range(0, len(raw), size)]

def mean_pixel_error(a, b):
    if not a or len(a) != len(b):
        raise ValueError("Invalid thumbnail dimensions")
    return sum(map(abs, map(operator.sub, a, b))) / len(a)

def match_checkpoints(checkpoints, frames, shots):
    """Match actual decoded video content, not host wall-clock timestamps.

    Android screenrecord may have a variable frame rate and its media duration
    can differ from host elapsed time. Timestamp is only a tie-breaker among
    visually matching frames. Consecutive identical states may share a frame.
    """
    validate_checkpoints(checkpoints)
    if not frames or len(checkpoints) != len(shots):
        raise ValueError("Missing native frames or screenshots")
    # A dialog can appear twice (Cancel then Confirm). A slightly better
    # pixel match at the second occurrence must not hide an intervening
    # dashboard checkpoint. Find the latest feasible frame for each
    # checkpoint backwards, retaining the original absolute error bound.
    # This guarantees a chronological continuation before applying the
    # original visual-score/host-time preference within that window.
    score_maps = []
    for shot in shots:
        scores = {frame: mean_pixel_error(frame, shot) for frame in dict.fromkeys(frames)}
        score_maps.append(scores)
    latest = [0] * len(checkpoints)
    bound = len(frames) - 1
    for i in range(len(checkpoints) - 1, -1, -1):
        scores = score_maps[i]
        index = next((j for j in range(bound, -1, -1)
                      if scores[frames[j]] <= MAX_MATCH_ERROR), None)
        if index is None:
            best = min(scores[frame] for frame in frames[:bound + 1])
            raise ValueError(f"Checkpoint {checkpoints[i]['name']} not found in chronological recording (pixel error {best:.2f})")
        latest[i] = bound = index

    matches = []
    previous = 0
    for point, scores, last in zip(checkpoints, score_maps, latest):
        best = min(scores[frame] for frame in frames[previous:last + 1])
        # Prefer an actual matching frame near the approximate host time.
        target = point["seconds"] * FPS
        limit = min(MAX_MATCH_ERROR, best + 0.25)
        index = min((i for i in range(previous, last + 1) if scores[frames[i]] <= limit),
                    key=lambda i: (abs(i - target), i))
        # Diagnostics only: exclude the contiguous matching moment around
        # the selected frame, so adjacent duplicate frames are not reported
        # as competing moments. The alternate may lie beyond the feasible
        # window; it is a visual diagnostic only, never a selection candidate.
        span_start = span_end = index
        while span_start > previous and scores[frames[span_start-1]] <= limit:
            span_start -= 1
        while span_end+1 < len(frames) and scores[frames[span_end+1]] <= limit:
            span_end += 1
        alternate = min((i for i in range(previous, len(frames))
                         if not span_start <= i <= span_end),
                        key=lambda i: (scores[frames[i]], abs(i-target), i), default=None)
        alternative = None
        if alternate is not None:
            error = scores[frames[alternate]]
            alternative = {"frame": alternate, "video_seconds": alternate / FPS,
                           "pixel_error": round(error, 4),
                           "error_delta": round(error - scores[frames[index]], 4),
                           "within_match_tolerance": error <= limit}
        matches.append({"name": point["name"], "frame": index,
                        "host_seconds": point["seconds"], "video_seconds": index / FPS,
                        "latest_feasible_frame": last,
                        "pixel_error": round(scores[frames[index]], 4),
                        "matching_span": {"first_frame": span_start, "last_frame": span_end},
                        "alternate_match": alternative})
        previous = index
    return matches

def locate_checkpoints(folder, variant, checkpoints):
    recording = folder / f"{variant}.mp4"
    duration(recording)  # Reject corrupt or expired recordings.
    frames = thumbnails(recording, True)
    validate_checkpoints(checkpoints)
    shots = [thumbnails(folder / f"{variant}-{point['name']}.png", False)[0]
             for point in checkpoints]
    return match_checkpoints(checkpoints, frames, shots), len(frames)

def plan_segments(left, right, left_end, right_end):
    if not left or [p["name"] for p in left] != [p["name"] for p in right]:
        raise ValueError("Before/after checkpoints differ; refusing to imply synchronization")
    for matches, count in ((left, left_end), (right, right_end)):
        previous = -1
        for match in matches:
            frame = match["frame"]
            if not valid_name(match["name"]) or not isinstance(frame, int) or not previous <= frame < count:
                raise ValueError("Invalid or unordered matched frame")
            previous = frame
    segments = []
    starts = [0, 0]
    def add_segment(name, ends, hold=0):
        # If both checkpoints show the same native frame, replay that real
        # frame rather than inventing footage or making a zero-length segment.
        actual_starts = [min(s, e-1) for s, e in zip(starts, ends)]
        lengths = [e-s for s,e in zip(actual_starts, ends)]
        count = max(lengths) + hold
        segments.append({"label": name, "starts": actual_starts, "ends": ends,
                         "frames": count, "padding": [count-n for n in lengths]})
    for a, b in zip(left, right):
        ends = [a["frame"]+1, b["frame"]+1]
        add_segment(a["name"], ends, FPS//2)
        starts = ends
    if starts != [left_end, right_end]:
        add_segment("end", [left_end, right_end])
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

def frame_count(path):
    return int(subprocess.check_output(["ffprobe","-v","error","-select_streams","v:0",
                                        "-show_entries","stream=nb_frames","-of","csv=p=0",str(path)]))

def compose_segment(before, after, segment, destination):
    filters = []
    for side, variant in enumerate(("BEFORE", "AFTER")):
        start, end = segment["starts"][side], segment["ends"][side]
        label = f"{variant} - {segment['label']}"
        filters.append(f"[{side}:v]setpts=PTS-STARTPTS,fps={FPS},trim=start_frame={start}:end_frame={end},setpts=PTS-STARTPTS,scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,setsar=1,tpad=stop_mode=clone:stop={segment['padding'][side]},pad=720:1340:0:60:color=black,drawtext=text='{label}':fontcolor=white:fontsize=24:x=(w-tw)/2:y=15[v{side}]")
    filters.append("[v0][v1]hstack=inputs=2:shortest=1[v]")
    ffmpeg("-i",before,"-i",after,"-filter_complex",";".join(filters),"-map","[v]",
           "-c:v","libx264","-pix_fmt","yuv420p","-crf","22",destination)
    if frame_count(destination) != segment["frames"]:
        raise RuntimeError(f"Incorrect frame count for checkpoint {segment['label']}")

def compose(folder):
    pair_screenshots(folder)
    before, after = folder/"before.mp4", folder/"after.mp4"
    checkpoints = [json.loads((folder/f"{v}-checkpoints.json").read_text()) for v in ("before","after")]
    left, left_end = locate_checkpoints(folder, "before", checkpoints[0])
    right, right_end = locate_checkpoints(folder, "after", checkpoints[1])
    segments = plan_segments(left, right, left_end, right_end)
    (folder/"alignment.json").write_text(json.dumps({
        "fps": FPS, "method": "native-screenshot-content-match",
        "max_pixel_error": MAX_MATCH_ERROR, "before": left, "after": right,
        "decoded_frame_counts": [left_end, right_end], "segments": segments}, indent=2))
    output = folder/"before-after.mp4"
    # Encode one segment at a time; a split/concat filter graph can buffer
    # several full-resolution recordings in RAM while waiting for other segments.
    with tempfile.TemporaryDirectory() as temp:
        temp = Path(temp)
        entries = []
        for i, segment in enumerate(segments):
            path = temp/f"segment-{i:03}.mp4"
            compose_segment(before, after, segment, path)
            entries.append(f"file '{path.name}'")
        listing = temp/"segments.txt"
        listing.write_text("\n".join(entries)+"\n")
        ffmpeg("-f","concat","-safe","1","-i",listing,"-c","copy","-movflags","+faststart",output)
    expected = sum(s["frames"] for s in segments)
    if frame_count(output) != expected:
        raise RuntimeError(f"Comparison lost frames; expected {expected}")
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
