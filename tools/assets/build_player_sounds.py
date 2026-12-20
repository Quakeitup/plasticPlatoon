#!/usr/bin/env python3
"""Build three voice variants and the Survival victory call from project sources."""
import argparse
import io
import math
from pathlib import Path
import random
import struct
import wave

ROOT = Path(__file__).resolve().parents[2] / 'baseq2'
RATE = 22050
# Pitch in semitones, low shelf gain, high shelf gain, soft saturation.
VOICES = ((-3.0, 1.23, .80, 1.6), (2.7, .82, 1.14, .65), (-1.1, .74, 1.3, 2.3))


def encode(samples, peak):
    gain = peak * 32767 / max(1e-6, max(map(abs, samples)))
    data = io.BytesIO()
    with wave.open(data, 'wb') as out:
        out.setparams((1, 2, RATE, 0, 'NONE', ''))
        out.writeframes(struct.pack(f'<{len(samples)}h', *(round(x * gain) for x in samples)))
    return data.getvalue()


def voices(path):
    with wave.open(str(path), 'rb') as src:
        assert src.getnchannels() == 2 and src.getsampwidth() == 2
        rate = src.getframerate()
        data = [(a + b) / 65536 for a, b in struct.iter_unpack('<hh', src.readframes(src.getnframes()))]
    peak = min(.94, max(map(abs, data)))
    for number, (pitch, bass, treble, drive) in enumerate(VOICES, 2):
        step = rate * 2 ** (pitch / 12) / RATE
        length = int((len(data) - 1) / step)
        low = smooth = 0
        samples = []
        for i in range(length):
            pos = i * step
            j = int(pos)
            sample = data[j] + (pos - j) * (data[j+1] - data[j])
            low += .09 * (sample - low)
            smooth += .68 * (sample - smooth)
            value = bass * low + treble * (smooth - low)
            fade = min(1, i / 40, (length - i - 1) / 90)
            samples.append(fade * math.tanh(value * drive))
        yield ROOT / f'players/soldier/voice{number}' / path.name, encode(samples, peak)


def victory():
    """A short bugle phrase with a snare pickup and two-part final chord."""
    rng = random.Random(742)
    samples = [0.] * (2 * RATE)
    for onset, duration, hz, volume in (
        (.04, .17, 392, .82), (.22, .11, 392, .72), (.34, .21, 523.25, .9),
        (.56, .20, 659.25, .94), (.78, .76, 784, 1.), (.78, .76, 523.25, .59),
    ):
        for i in range(int(duration * RATE)):
            t = i / RATE
            phase = math.tau * hz * (t - .0004 * (1 - math.exp(-t * 85)))
            envelope = min(1, t / .016, (duration - t) / .064) * math.exp(-1.3 * t)
            horn = sum(amp * math.sin(k * phase) for k, amp in
                       enumerate((1, .65, .36, .18, .11, .055), 1))
            samples[round(onset * RATE) + i] += volume * horn * envelope
    for onset, gain in ((0, .55), (.06, .36), (.12, .4), (.33, .8), (.71, .45), (.78, .96)):
        last = 0
        for i in range(RATE // 4):
            t = i / RATE
            noise = rng.uniform(-1, 1)
            hit = (noise - last) * .46 + math.sin(math.tau * (210 - 180*t) * t)
            samples[round(onset * RATE) + i] += gain * hit * math.exp(-32*t)
            last = noise
    for i in range(len(samples) - 1, 0, -1):
        for delay, mix in ((1537, .16), (2873, .1), (5100, .05)):
            if i >= delay:
                samples[i] += mix * samples[i - delay]
    return encode(samples, .86)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify', action='store_true')
    args = parser.parse_args()
    files = {ROOT / 'sound/misc/round_win.wav': victory()}
    for source in sorted((ROOT / 'sound/player/male').glob('*.wav')):
        files.update(voices(source))
    for path, data in files.items():
        if path.exists() and path.read_bytes() == data:
            continue
        if args.verify:
            raise SystemExit(f'Out of date: {path}')
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    print(f'Checked {len(files)} player and victory sounds')


if __name__ == '__main__':
    main()
