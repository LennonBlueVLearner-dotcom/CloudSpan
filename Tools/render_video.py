"""Mux CloudSpan's 30 Hz UE frame capture and its own timed sound cues. Python 3.10+, FFmpeg."""
from __future__ import annotations
import argparse
from array import array
from pathlib import Path
import csv
import json
import shutil
import subprocess
import sys
import wave

ROOT = Path(__file__).resolve().parents[1]
RATE = 48000
FPS = 30
WARMUP = 12

SOUND_IDS = ("S_Snap", "S_Set", "S_Crack", "S_Bell")


def read_wav(stem: str, channels: int) -> array:
    with wave.open(str(ROOT / "Foley" / (stem + ".wav")), "rb") as stream:
        if (stream.getframerate(), stream.getnchannels(), stream.getsampwidth()) != (RATE, channels, 2):
            raise ValueError(f"{stem} must be 48 kHz, {channels} channel, 16-bit PCM")
        data = array("h", stream.readframes(stream.getnframes()))
        if sys.byteorder == "big":
            data.byteswap()
        return data


def mix(folder: Path, frames: int, step: int) -> Path:
    samples = frames * RATE // FPS
    ambience = read_wav("S_Pass", 2)
    fx = [read_wav(name, 1) for name in SOUND_IDS]
    track = array("f", (ambience[k % len(ambience)] * 0.072 for k in range(2*samples)))
    events = []
    with (folder / "Events.csv").open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.reader(stream):
            if len(row) < 2:
                continue
            if row[1] == "check" and row[-1] != "1":
                raise ValueError("Capture reported failure " + repr(row))
            if row[1] != "cue":
                continue
            frame = (int(row[0]) - WARMUP) / step
            sound = int(row[2])
            volume, pitch = float(row[3]), float(row[4])
            if frame < 0 or frame >= frames:
                continue
            if not (0.1 < pitch < 5):
                raise ValueError(repr(row))
            events.append(dict(frame=frame, source=SOUND_IDS[sound], volume=volume, pitch=pitch))
            source = fx[sound]
            offset = round(frame * RATE / FPS)
            for k in range(min(samples-offset, int((len(source)-1)/pitch))):
                x = pitch * k
                i = int(x)
                sample = (source[i] + (source[i+1] - source[i]) * (x-i)) * volume
                a = 2 * (offset + k)
                track[a] += sample
                track[a+1] += sample
    if set(event["source"] for event in events) != set(SOUND_IDS):
        raise ValueError(f"Expected all four cues, got {events!r}")
    for k in range(RATE//2):
        fade = min(1.0, k/(RATE*0.45))
        for c in range(2):
            track[2*k+c] *= min(1., fade*4)
            track[2*(samples-1-k)+c] *= fade
    peak = max(map(abs, track))
    gain = min(1.8, 25800 / peak)
    pcm = array("h", (round(x * gain) for x in track))
    if sys.byteorder == "big":
        pcm.byteswap()
    output = folder / "CloudSpan-Mix.wav"
    with wave.open(str(output), "wb") as stream:
        stream.setnchannels(2)
        stream.setsampwidth(2)
        stream.setframerate(RATE)
        stream.writeframes(pcm.tobytes())
    metadata = dict(peak_before_gain=peak, gain=gain, frames=frames, fps=FPS, sounds=events)
    (folder / "CueSheet.json").write_text(json.dumps(metadata, indent=2), encoding="utf-8")
    print(f"{len(events)} cues / peak after gain {peak * gain / 32768:.3f}")
    return output


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path, help="directory containing UE frame images and Events.csv")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--trail", action="store_true", help="use the 60 Hz character pass sampled at 30 frames per second")
    parser.add_argument("--ffmpeg", default=shutil.which("ffmpeg"))
    parser.add_argument("--threads", type=int, default=4)
    args = parser.parse_args()
    if not args.ffmpeg:
        parser.error("Install FFmpeg with libx264, or specify --ffmpeg PATH")
    frames, step = (420, 2) if args.trail else (780, 1)
    folder = args.capture.resolve()
    files = [folder / f"Frame{i:04d}.png" for i in range(frames)]
    size = None
    for path in files:
        with path.open("rb") as f:
            data = f.read(24)
        if data[:8] != b"\x89PNG\r\n\x1a\n" or path.stat().st_size < 2048:
            raise ValueError(f"Missing/empty frame {path}")
        if size is None:
            size = data[16:24]
        if data[16:24] != size:
            raise ValueError(f"Inconsistent size in {path}")
    print("UE capture", int.from_bytes(size[:4], "big"), "x", int.from_bytes(size[4:], "big"))
    audio = mix(folder, frames, step)
    out = (args.output or ROOT / "Results" / ("Walkway.mp4" if args.trail else "CloudSpan.mp4")).resolve()
    out.parent.mkdir(parents=True, exist_ok=True)
    ff = [args.ffmpeg, "-hide_banner", "-loglevel", "error", "-nostdin"]
    subprocess.run(ff + [
        "-y", "-threads", "2", "-framerate", str(FPS), "-start_number", "0",
        "-i", str(folder / "Frame%04d.png"), "-i", str(audio),
        "-map", "0:v:0", "-map", "1:a:0", "-frames:v", str(frames),
        "-t", str(frames/FPS), "-c:v", "libx264", "-preset", "fast", "-crf", "17",
        "-threads", str(args.threads), "-pix_fmt", "yuv420p",
        "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart",
        "-metadata", ("title=CloudSpan / 栈桥试跑" if args.trail else "title=CloudSpan / 云脊邮路"), str(out)
    ], check=True)
    subprocess.run(ff + ["-xerror", "-i", str(out), "-map", "0:v", "-map", "0:a", "-f", "null", "-"], check=True)
    print("Verified", out, out.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
