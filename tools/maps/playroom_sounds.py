"""Import the Playroom recordings from the project root as positional PCM16."""

from pathlib import Path
import struct
import wave

ROOT = Path(__file__).resolve().parents[2]
SOUNDS = ('bounce', 'drum', 'munch', 'train_drone',
          'train_whistle1', 'train_whistle2', 'train_whistle3')
FILES = tuple(f'sound/toyroom/{name}.wav' for name in SOUNDS)


def import_sound(name, destination):
    with wave.open(str(ROOT / f'{name}.wav')) as source:
        if source.getparams()[:3] != (2, 2, 48000):
            raise ValueError(f'Expected 48 kHz stereo PCM16 for {name}')
        data = source.readframes(source.getnframes())
    samples = [(lft + rgt) / 2 for lft, rgt in struct.iter_unpack('<hh', data)]
    if name == 'bounce':
        # Keep the attack at 110 ms. Fade out the low-level tail after the hit.
        samples = samples[4800:26880]
        for i in range(1920):
            samples[-1 - i] *= i / 1920
    # Pads, health and the drone play at full engine volume. Whistle gain
    # is set on the railcar instead to preserve the first recording's peaks.
    gain = {'train_drone': 0.825, 'bounce': 2.25, 'drum': 1.125, 'munch': 1.5}.get(name, 1)
    pcm = struct.pack(f'<{len(samples)}h', *(round(x * gain) for x in samples))
    with wave.open(str(destination), 'wb') as output:
        output.setparams((1, 2, 48000, 0, 'NONE', 'not compressed'))
        output.writeframes(pcm)


if __name__ == '__main__':
    for name, path in zip(SOUNDS, FILES):
        import_sound(name, ROOT / 'baseq2' / path)
