"""Deterministic original combat Foley. Standard-library synthesis; no sampled assets."""
import array
import hashlib
import json
import math
import pathlib
import random
import sys
import wave

RATE = 48000
ROOT = pathlib.Path(__file__).resolve().parents[1]
DESTINATION = ROOT / "SourceAssets" / "CombatAudio"
TAU = math.tau


def lowpass(samples, cutoff):
    alpha = 1.0 - math.exp(-TAU * cutoff / RATE)
    output, state = [], 0.0
    for sample in samples:
        state += alpha * (sample - state)
        output.append(state)
    return output


def noise(length, seed, low=120, high=3200):
    rng = random.Random(seed)
    broad = lowpass([rng.uniform(-1, 1) for _ in range(length)], high)
    bottom = lowpass(broad, low)
    return [a - b for a, b in zip(broad, bottom)]


def envelope(time, duration, attack=0.008, decay=9):
    entrance = min(1, max(0, time / attack))
    entrance = entrance * entrance * (3 - 2 * entrance)
    release = min(1, max(0, (duration - time) / 0.018))
    return entrance * math.exp(-time * decay) * release * release


def harmonic(phase):
    return (math.sin(phase) + 0.28 * math.sin(phase * 2.01) + 0.10 * math.sin(phase * 3.03)) / 1.38


def motion(duration, seed, weight):
    count = round(duration * RATE)
    air = noise(count, seed, 220, 3000)
    body = lowpass(air, 650)
    return [(air[i] * (0.65 + 0.35 * math.sin(math.pi * i / count)) + body[i] * weight)
            * math.sin(math.pi * i / count) ** 1.8 for i in range(count)]


def impact(duration, seed, fundamental, brightness):
    count = round(duration * RATE)
    texture = noise(count, seed, 110, brightness)
    phase, output = 0.0, []
    for i in range(count):
        time = i / RATE
        phase += TAU * fundamental * (0.48 + 0.52 * math.exp(-time * 22)) / RATE
        body = harmonic(phase) * 0.58 * math.exp(-time * 20)
        contact = texture[i] * 0.95 * math.exp(-time * 35)
        output.append((body + contact) * envelope(time, duration, attack=0.003, decay=4))
    return output


def chime(duration, frequencies, spacing, seed):
    count = round(duration * RATE)
    texture = noise(count, seed, 500, 2400)
    output = [0.0] * count
    for index, frequency in enumerate(frequencies):
        offset = index * spacing
        for i in range(round(offset * RATE), count):
            time = i / RATE - offset
            phase = TAU * frequency * time
            soft = harmonic(phase) + 0.13 * math.sin(phase * 0.5)
            output[i] += (soft * 0.22 + texture[i] * math.exp(-time * 60) * 0.4) * envelope(time, duration - offset, decay=13)
    return output


def telegraph():
    duration = 0.38
    count = round(duration * RATE)
    air = noise(count, 610, 140, 1200)
    output = [0.0] * count
    for offset, frequency in [(0.0, 230), (0.12, 310)]:
        for i in range(round(offset * RATE), count):
            time = i / RATE - offset
            output[i] += (0.55 * harmonic(TAU * frequency * time) + air[i] * 0.5) * envelope(time, duration - offset, attack=0.006, decay=20)
    return output


def encode(samples, peak):
    # Gentle saturation, DC removal and explicit edge fades prevent harsh transients/clicks.
    samples = [math.tanh(sample * 1.4) for sample in samples]
    mean = sum(samples) / len(samples)
    samples = [sample - mean for sample in samples]
    fade = round(0.004 * RATE)
    for index in range(min(fade, len(samples) // 2)):
        factor = 0.5 - 0.5 * math.cos(math.pi * index / fade)
        samples[index] *= factor
        samples[-1 - index] *= factor
    gain = peak / max(abs(sample) for sample in samples)
    encoded = array.array("h", (round(max(-1, min(1, sample * gain)) * 32767) for sample in samples))
    if sys.byteorder != "little":
        encoded.byteswap()
    return encoded


def save(path, pcm):
    with wave.open(str(path), "wb") as stream:
        stream.setnchannels(1)
        stream.setsampwidth(2)
        stream.setframerate(RATE)
        stream.writeframes(pcm.tobytes())


def audit(path):
    with wave.open(str(path), "rb") as stream:
        assert stream.getnchannels() == 1 and stream.getsampwidth() == 2 and stream.getframerate() == RATE
        pcm = array.array("h", stream.readframes(stream.getnframes()))
    if sys.byteorder != "little":
        pcm.byteswap()
    values = [sample / 32768 for sample in pcm]
    peak = max(abs(sample) for sample in values)
    rms = math.sqrt(sum(sample * sample for sample in values) / len(values))
    assert 0.02 < rms < 0.25, (path, rms)
    assert peak <= 0.501 and values[0] == 0 and values[-1] == 0
    assert not any(abs(sample) >= 32767 for sample in pcm), "Clipped output"
    return dict(file=path.name, duration_seconds=round(len(pcm) / RATE, 4), sample_rate=RATE,
                channels=1, peak=round(peak, 5), rms=round(rms, 5), rms_dbfs=round(20 * math.log10(rms), 2),
                sha256=hashlib.sha256(path.read_bytes()).hexdigest())


def main():
    DESTINATION.mkdir(parents=True, exist_ok=True)
    sounds = {
        "Swing": motion(0.24, 1001, 0.8),
        "Hit": impact(0.18, 2002, 210, 2900),
        "Kill": chime(0.36, [740, 554], 0.065, 3003),
        "Hurt": impact(0.25, 4004, 125, 1500),
        "Dash": motion(0.29, 5005, 0.35),
        "Telegraph": telegraph(),
        "Upgrade": chime(0.64, [523.25, 659.25, 783.99], 0.095, 7007),
    }
    report, preview = [], array.array("h")
    for cue, samples in sounds.items():
        pcm = encode(samples, 0.43 if cue in ("Upgrade", "Telegraph") else 0.48)
        path = DESTINATION / f"SFX_{cue}.wav"
        save(path, pcm)
        result = audit(path)
        report.append(result)
        preview.extend(pcm)
        preview.extend([0] * round(0.22 * RATE))
        print(f"{cue:10} {result['duration_seconds']:.2f}s  peak={result['peak']:.3f} RMS={result['rms_dbfs']:.2f} dBFS")
    save(DESTINATION / "CombatAudioPreview.wav", preview)
    (DESTINATION / "manifest.json").write_text(json.dumps({
        "origin": "Original deterministic mathematical synthesis; no external recordings or samples.",
        "generator": "Scripts/GenerateCombatAudio.py", "format": "PCM 16-bit mono 48000 Hz",
        "preview_order": list(sounds), "assets": report}, ensure_ascii=False, indent=2), encoding="utf-8")
    (DESTINATION / "README.md").write_text(
        "# Combat audio sources\n\nAll sounds are original procedural synthesis from the project's "
        "`Scripts/GenerateCombatAudio.py`, using filtered noise, layered harmonics and shaped envelopes. "
        "No third-party audio or recordings are included. Re-run that script to regenerate identical WAVs.\n\n"
        "`CombatAudioPreview.wav` plays Swing, Hit, Kill, Hurt, Dash, Telegraph and Upgrade in that order. "
        "It is a listening sample and is not imported. See `manifest.json` for peak, RMS, duration and hashes.\n",
        encoding="utf-8")


if __name__ == "__main__":
    main()
