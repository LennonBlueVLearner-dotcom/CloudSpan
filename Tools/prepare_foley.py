"""Slice a local pair of generated effects / wind WAVs. The UE sample already includes the resulting sounds."""
import array
import math
from pathlib import Path
import sys
import wave

root = Path(__file__).resolve().parents[1]
dest = root / "Foley"
dest.mkdir(exist_ok=True)

def load(path):
    with wave.open(str(path), "rb") as f:
        assert (f.getframerate(), f.getsampwidth(), f.getnchannels()) == (48000, 2, 2)
        return array.array("h", f.readframes(f.getnframes()))

def save(name, pcm, channels):
    peak = max(abs(s) for s in pcm)
    assert peak > 10
    gain = 23200 / peak
    content = array.array("h", (round(x * gain) for x in pcm))
    with wave.open(str(dest / (name + ".wav")), "wb") as f:
        f.setnchannels(channels)
        f.setsampwidth(2)
        f.setframerate(48000)
        f.writeframes(content.tobytes())
    print(name, round(len(content) / (48000 * channels), 4), max(map(abs, content)))

fx = load(sys.argv[1])
for key, low, high in [("Snap", .2, 1.28), ("Set", 2., 3.56), ("Crack", 4., 6.74), ("Bell", 7., 8.98)]:
    samples = fx[int(low*96000):int(high*96000)]
    mono = [(x+y)*.5 for x,y in zip(samples[0::2], samples[1::2])]
    onset = next(i for i,v in enumerate(mono) if abs(v)>90)
    mono = mono[max(0, onset-420):]
    for j in range(2200):
        mono[-1-j] *= j/2200
    for j in range(100):
        mono[j] *= j/100
    save("S_"+key, mono, 1)
wind = load(sys.argv[2])
n = 48000 * 2 * 2
loop = array.array("h", wind[n:])
for i in range(n):
    t = (i//2)/(n//2-1)
    a = math.cos(.5*math.pi*t)
    b = math.sin(.5*math.pi*t)
    loop[-n+i] = round(a * wind[-n+i]+b * wind[i])
save("S_Pass", loop, 2)
