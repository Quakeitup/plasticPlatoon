#!/usr/bin/env python3
"""Import the private audition ZIP or verify the packaged mono clips without it."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

from import_soldier_sounds import ROOT, mono_wav

ZIP_SHA256 = '64012c91a03d14ed6a011f08dab182338e1ac078d7219334763ef162119bbeb0'
MANIFEST = Path(__file__).with_name('voices-manifest.json')
OUTPUT = ROOT / 'baseq2/sound/voices'
BANKS = ('soldier_01', 'soldier_02', 'soldier_03', 'soldier_04',
         'zombie_01', 'zombie_02', 'monstrosity_pain', 'monstrosity_roar')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--source', type=Path)
    mode.add_argument('--verify', action='store_true')
    args = parser.parse_args()
    files = {}
    if args.source:
        if hashlib.sha256(args.source.read_bytes()).hexdigest() != ZIP_SHA256:
            parser.error('expected original Plastic_Platoon_Enemy_Vocals.zip')
        OUTPUT.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(args.source) as archive:
            for bank in BANKS:
                for take in range(1, 5):
                    name = f'{bank}_{take:02}.wav'
                    data, _ = mono_wav(archive.read(f'{bank}/{name}'))
                    (OUTPUT / name).write_bytes(data)
    for bank in BANKS:
        for take in range(1, 5):
            name = f'{bank}_{take:02}.wav'
            data = (OUTPUT / name).read_bytes()
            mono, info = mono_wav(data)
            if mono != data or info['sample_rate'] != 48000 or not info['frames']:
                parser.error(f'invalid mono PCM16 clip {name}')
            files[name] = hashlib.sha256(data).hexdigest()
    manifest = dict(source='Plastic_Platoon_Enemy_Vocals.zip', source_sha256=ZIP_SHA256,
                    provenance='ElevenLabs Sound Effects v3. The project owner confirmed redistribution rights for the 32 game-ready clips.',
                    mono_pcm16_48000_sha256=files)
    if args.verify:
        if manifest != json.loads(MANIFEST.read_text()):
            parser.error('voice recording hash mismatch')
    else:
        MANIFEST.write_text(json.dumps(manifest, indent=2) + '\n')
    print(f'{len(files)} mono voice recordings checked')


if __name__ == '__main__':
    main()
