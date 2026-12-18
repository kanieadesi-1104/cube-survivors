"""Evaluate an isolated -audiosurvey recording. No input device is used."""
from __future__ import annotations

import argparse
from array import array
import hashlib
import json
import math
from pathlib import Path
import re
import sys
import wave


def db(value: float) -> float:
    return round(20 * math.log10(max(value / 32768, 1e-6)), 2)


def inspect_recording(path: Path) -> dict:
    with wave.open(str(path), "rb") as stream:
        channels, width, rate, frames = stream.getparams()[:4]
        if width != 2 or channels < 2 or not frames:
            raise ValueError(f"Expected stereo or wider PCM16, got {stream.getparams()}")
        data = array("h", stream.readframes(frames))
        if sys.byteorder != "little":
            data.byteswap()
    seconds = frames / rate
    report = {
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "channels": channels,
        "sampleRate": rate,
        "seconds": round(seconds, 3),
        "peakDb": db(max(map(abs, data))),
        "clippedSamples": sum(abs(v) >= 32767 for v in data),
    }
    # A device may buffer a few blocks on startup. Use the stable middle
    # of each window and leave transients room to propagate.
    windows = {
        "camp": (2.6, 4.7), "gate": (7.0, 7.95), "drive": (10.2, 11.0),
        "elite": (13.2, 14), "tide": (17.4, 19.9), "forge": (23.0, 25.8),
        "guard": (28.9, 30.9), "axis": (34.0, 36.8), "dawn": (39.2, 42.8),
        "mute": (43.6, 44.65), "left": (44.8, 46.6), "right": (46.8, 48.6),
        "ambience": (49.5, 51.8), "music": (52.6, 54.6),
    }
    voices = [x for material in ("Stone", "Board", "Iron", "Water") for x in
              (f"Step{material}L", f"Step{material}R", f"Land{material}")]
    voices += [f"Weapon{w}" + (f"V{v}" if v else "") for w in range(6) for v in range(3)]
    for i, name in enumerate(voices):
        at = 56 + .8 * i
        windows[name] = (at-.1, at+.54)
    windows["priority"] = (79.91, 80.83)
    windows["quiet"] = (81.4, 81.87)
    sections = {}
    for label, (begin, end) in windows.items():
        segment = data[int(rate * begin) * channels:int(rate * end) * channels]
        if not segment:
            raise ValueError(f"Recording ended before {label} ({seconds:.3f} s)")
        def rms(values):
            return db(math.sqrt(sum(v * v for v in values) / len(values)))
        sections[label] = {
            "rmsDb": rms(segment),
            "leftDb": rms(segment[0::channels]),
            "rightDb": rms(segment[1::channels]),
        }
    report["sections"] = sections
    checks = {
        "duration": 81 <= seconds <= 83.5,
        "noHardClipping": report["clippedSamples"] == 0,
        "silence": sections["mute"]["rmsDb"] < -85 and sections["quiet"]["rmsDb"] < -85,
        "leftWarning": sections["left"]["leftDb"] - sections["left"]["rightDb"] > 5,
        "rightWarning": sections["right"]["rightDb"] - sections["right"]["leftDb"] > 5,
    }
    for name, value in sections.items():
        if name not in ("mute", "quiet"):
            checks[f"sound-{name}"] = value["rmsDb"] > -67
    report["checks"] = checks
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    args = parser.parse_args()
    log = (args.folder / "Audio.log").read_text(encoding="utf-8", errors="replace")
    found = list(args.folder.rglob("Survey.wav"))
    errors = re.findall(r"(?:AUDIO_PROBE FAIL|SCORE invalid loop|Missing cue |Fatal error:|Assertion failed:|Handled ensure)[^\r\n]*", log)
    passed = re.findall(r"AUDIO_PROBE PASS section=(\w+)", log)
    themes = re.findall(r"SCORE theme=(\w+) bpm=\d+ stems=\d+ quartz=1", log)
    if passed != "camp gate drive elite tide forge guard axis dawn".split():
        errors.append(f"Transitions incomplete: {passed}")
    if themes != "Camp Gate Tide Furnace Sentinel Axis Dawn".split():
        errors.append(f"Unexpected Quartz clocks: {themes}")
    if "AUDIO_PROBE COMPLETE failures=0 cues=2" not in log:
        errors.append("No clean audio probe completion")
    voices = re.findall(r"AUDIO_PROBE VOICE sound=SFX_(\w+) time=([\d.]+) volume=([\d.]+)", log)
    if len(voices) != 33 or len({e[0] for e in voices[:30]}) != 30:
        errors.append(f"Expected 30 isolated and 3 simultaneous sounds, found {len(voices)}")
    elif [e[0] for e in voices[30:]] != ["Bow", "StepWaterL", "Weapon4"]:
        errors.append("Missing warning priority check")
    recorded = {}
    if len(found) == 1:
        try:
            recorded = inspect_recording(found[0])
            errors.extend(key for key, ok in recorded["checks"].items() if not ok)
        except (OSError, ValueError, EOFError, wave.Error) as exc:
            errors.append(str(exc))
    else:
        errors.append(f"Expected one mixer recording. Found {len(found)}")
    result = {"passed": not errors, "errors": errors, "quartz": themes, "transitions": passed,
              "voices": voices, "recording": recorded, "scope": "Game submix only. Does not assess speakers, headphones or player recognition."}
    (args.folder / "Measurements.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"passed": not errors, "errors": errors, "transitions": passed, "peakDb": recorded.get("peakDb")}))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
