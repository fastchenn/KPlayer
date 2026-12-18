#!/usr/bin/env python3
"""Generate reproducible media from testsrc2 and our existing synthetic VBR fixture."""
import argparse
from pathlib import Path
import shutil
import subprocess


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if not shutil.which("ffmpeg") or not shutil.which("ffprobe"):
        raise SystemExit("Long-video regression fixtures require FFmpeg and ffprobe on PATH")
    output = args.output
    output.mkdir(parents=True, exist_ok=True)
    root = Path(__file__).resolve().parents[1]
    def ffmpeg(*args):
        subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", *map(str, args)], check=True)
    ffmpeg("-stream_loop", "5", "-i", root / "playback/mpv/src/test/resources/profile5-uhd-loop.mp4",
           "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000:duration=18",
           "-map", "0:v", "-map", "1:a", "-c:v", "copy", "-tag:v", "dvh1", "-strict", "unofficial",
           "-c:a", "aac", "-b:a", "48k", "-t", "18", "-movflags", "+faststart", output / "profile5-uhd.mp4")
    ffmpeg("-i", root / "playback/mpv/src/test/resources/timeline-vbr.mkv", "-c:v", "copy", "-c:a", "aac", "-b:a", "32k", output / "timeline-vbr.mp4")
    with (output / "timeline-vbr-mp4-packets.json").open("w") as report:
        subprocess.run(["ffprobe", "-v", "error", "-show_entries", "packet=stream_index,pts_time,duration_time,pos,size,flags", "-of", "json", str(output / "timeline-vbr.mp4")], stdout=report, check=True)
    ffmpeg("-f", "lavfi", "-i", "testsrc2=size=160x90:rate=1/5:duration=10800", "-an", "-c:v", "libx264", "-preset", "ultrafast", "-crf", "28", "-g", "12", "-bf", "0", output / "timeline-3h.mp4")
    ffmpeg("-i", output / "timeline-3h.mp4", "-c", "copy", output / "timeline-3h.mkv")
    # Fixed five-second GOPs and offset colour bands let PixelCopy distinguish a new
    # picture from the old one even when a keyframe is just beyond the requested time.
    ffmpeg("-f", "lavfi", "-i", "testsrc2=size=640x360:rate=24:duration=60",
           "-f", "lavfi", "-i", "aevalsrc=0.2*sin(2*PI*t*if(lt(t,8),220,if(lt(t,18),440,if(lt(t,28),660,880)))):d=60:s=48000".replace(",", r"\,"),
           "-vf", ",".join(f"drawbox=x=220:y=100:w=200:h=160:c={color}:t=fill:enable='between(t,{start},{start+9.99})'"
                         for start, color in [(0, "yellow"), (8, "red"), (18, "lime"), (28, "blue")]),
           "-c:v", "libx264", "-preset", "veryfast", "-g", "120", "-keyint_min", "120", "-sc_threshold", "0",
           "-b:v", "1600k", "-minrate", "1600k", "-maxrate", "1600k", "-bufsize", "1600k",
           "-x264-params", "nal-hrd=cbr", "-c:a", "aac", "-b:a", "64k", "-movflags", "+faststart", output / "seek-colours.mp4")



if __name__ == "__main__":
    main()
