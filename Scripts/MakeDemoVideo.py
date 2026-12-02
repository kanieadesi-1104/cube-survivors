"""Encode engine viewport frames using their actual capture timestamps."""
import argparse
import datetime
import pathlib
import re
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("frames", type=pathlib.Path)
parser.add_argument("log", type=pathlib.Path)
parser.add_argument("output", type=pathlib.Path)
parser.add_argument("--ffmpeg", required=True)
parser.add_argument("--frame-timestamps", action="store_true",
                    help="Use original PNG write times when a packaged build omits screenshot log timestamps")
parser.add_argument("--room-input", action="store_true",
                    help="Use the real game-clock samples from a RoomMedia input verification")
args = parser.parse_args()
pattern = re.compile(r'\[([\d.]+-[\d.:]+)\].*Tracing Screenshot "(frame-\d+)"')
entries = []
for line in args.log.read_text(encoding="utf-8", errors="replace").splitlines():
    match = pattern.search(line)
    if match:
        stamp = datetime.datetime.strptime(match[1], "%Y.%m.%d-%H.%M.%S:%f")
        path = (args.frames / (match[2] + ".png")).resolve()
        if path.exists():
            entries.append((stamp, path))
if args.frame_timestamps:
    entries = [(datetime.datetime.fromtimestamp(path.stat().st_mtime), path.resolve())
               for path in sorted(args.frames.glob("frame-*.png"))]
    print("Timing source: original capture PNG last-write timestamps")
if args.room_input:
    entries = []
    for name, seconds in re.findall(r"BUILD_FRAME file=(room2-\d+) game=([\d.]+)", args.log.read_text(encoding="utf-8", errors="replace")):
        path = (args.frames / (name + ".png")).resolve()
        if path.exists():
            entries.append((datetime.datetime(2000, 1, 1) + datetime.timedelta(seconds=float(seconds)), path))
    print("Timing source: game-clock samples from the packaged room-input run")
if len(entries) < 2:
    raise RuntimeError("Missing capture frames or timestamp log")
args.output.parent.mkdir(parents=True, exist_ok=True)
concat = args.output.with_suffix(".frames.txt")
with concat.open("w", encoding="utf-8") as stream:
    for index, (stamp, path) in enumerate(entries):
        stream.write("file '" + path.as_posix().replace("'", "'\\''") + "'\n")
        duration = (entries[index + 1][0] - stamp).total_seconds() if index + 1 < len(entries) else 0.1
        stream.write(f"duration {max(0.001, duration):.6f}\n")
    stream.write("file '" + entries[-1][1].as_posix() + "'\n")
subprocess.run([args.ffmpeg, "-y", "-f", "concat", "-safe", "0", "-i", str(concat),
                "-c:v", "libx264", "-preset", "fast", "-crf", "21", "-pix_fmt", "yuv420p",
                "-fps_mode", "vfr", "-movflags", "+faststart", str(args.output)], check=True)
print(f"Encoded {len(entries)} frames; capture duration {(entries[-1][0] - entries[0][0]).total_seconds():.2f}s")
