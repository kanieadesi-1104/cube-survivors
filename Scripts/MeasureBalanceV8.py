"""Summarize packaged room-input evidence from a single verification directory."""

import argparse
import csv
import json
import math
import re
from pathlib import Path


def fields(line):
    return dict(re.findall(r"(\w+)=([^\s]+)", line))


def percentile(values, q):
    return sorted(values)[math.ceil(q * len(values)) - 1] if values else None


def read_case(path):
    report = json.loads(path.read_text(encoding="utf-8-sig"))
    if not isinstance(report, dict) or report.get("Suite") != "Input":
        return None
    log = Path(report["Log"])
    result = dict(case=path.stem, seed=report["Seed"], role=report["Role"], passed=report["Passed"])
    fps = re.search(r"-(\d+)fps", path.stem)
    result["requestedFPS"] = int(fps[1]) if fps else 0
    result["outcome"] = report.get("Summary", "")
    waves, starts, releases, movement = [], [], [], []
    wave_clock = {}
    with log.open(encoding="utf-8-sig", errors="replace") as stream:
        for line in stream:
            if "V8_PRESSURE event=begin " in line:
                w = fields(line)
                wave_clock[(w["floor"], w["room"], w["wave"])] = float(w["t"])
            elif "V8_PRESSURE event=end " in line:
                waves.append(fields(line))
            elif "V8_PRESSURE event=eligibility " in line:
                w = fields(line)
                movement.append(float(w["firstMovement"]))
            elif "V8_ATTACK event=start " in line:
                starts.append(fields(line))
            elif "V8_ATTACK event=release " in line:
                releases.append(fields(line))
    result.update(report.get("Encounter", {}))
    result["waves"] = len(waves)
    if not waves:
        return result
    result["profile"] = waves[0]["profile"]
    result["starts"] = sum(int(w["starts"]) for w in waves)
    result["releases"] = sum(int(w["releases"]) for w in waves)
    result["hits"] = sum(int(w["hits"]) for w in waves)
    result["firstWaveThreat"] = float(waves[0]["firstThreat"])
    if wave_clock:
        initial = min(wave_clock.values())
        first = [wave_clock[(w["floor"], w["room"], w["wave"])] + float(w["firstThreat"]) for w in waves
                 if w["room"] == "1" and w["floor"] == "1" and float(w["firstThreat"]) >= 0]
        result["firstRoomThreat"] = round(min(first) - initial, 3) if first else None
    result["movementP95"] = percentile([x for x in movement if x >= 0], .95)
    result["movementMax"] = max((x for x in movement if x >= 0), default=None)
    result["wavesWithoutMeasuredMovement"] = sum(x < 0 for x in movement)
    result["overBudget"] = sum(int(s["budget"]) > int(s["limit"]) for s in starts)
    result["waitP95"] = percentile([float(s["wait"]) for s in starts], .95)
    result["waitMax"] = max((float(s["wait"]) for s in starts), default=None)
    result["waveWaitP95Max"] = max((float(w["waitP95"]) for w in waves if int(w["starts"])), default=None)
    result["wavesOverWaitP95"] = sum(float(w["waitP95"]) > 1. for w in waves)
    result["eligibleP95"] = percentile([float(s["wait"]) for s in starts if s["blocked"] == "0"], .95)
    spacings = [float(r["spacing"]) for r in releases if float(r["spacing"]) >= 0.]
    result["spacingMin"] = min(spacings, default=None)
    result["shortSpacing"] = sum(s < .1795 for s in spacings)
    # Room 1 teaches the first dive. Rooms 2 and 3 are the subsequent main-route combat rooms.
    for name, rooms, minimum_wave in (("opening", {"1"}, 1), ("room2", {"2"}, 1), ("room3", {"3"}, 1),
                                      ("mixed", {"2", "3"}, 1),
                                      ("mixedWaves", {"2", "3"}, 2)):
        selected = [w for w in waves if w["floor"] == "1" and w["room"] in rooms
                    and int(w["wave"]) >= minimum_wave]
        duration = sum(float(w["combat"]) for w in selected)
        result[name + "Seconds"] = round(duration, 3)
        gap = sum(float(w["gap3"]) for w in selected)
        result[name + "GapSeconds"] = round(gap, 3)
        if duration:
            result[name + "GapShare"] = round(gap / duration, 4)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    cases = []
    for file in sorted(args.directory.rglob("*.json")):
        if file.name != "Metrics.json":
            data = read_case(file)
            if data is not None:
                cases.append(data)
    if not cases:
        parser.error("No room-input reports found")
    (args.directory / "Metrics.json").write_text(json.dumps(cases, indent=2), encoding="utf-8")
    with (args.directory / "Metrics.csv").open("w", newline="", encoding="utf-8-sig") as output:
        writer = csv.DictWriter(output, fieldnames=list(dict.fromkeys(k for c in cases for k in c)))
        writer.writeheader()
        writer.writerows(cases)
    print(f"{len(cases)} cases, {sum(c['passed'] for c in cases)} passed")


if __name__ == "__main__":
    main()
