#!/usr/bin/env python3
"""Check the specialty pickup builds and M-8 flight model without art tools."""
import hashlib
import json
from pathlib import Path
import struct

from build_projectile_overlays import (archive_members, atomic_write, untouched_fingerprint,
                                       updated_archive)

ROOT = Path(__file__).resolve().parents[2]
HERE = ROOT / 'tools/assets'
SOURCE = HERE / 'sources/pickups'
MANIFEST = HERE / 'field-pickups-manifest.json'
MODELS = {
    'light': 'items/ammo/light_bullets/tris',
    'mines': 'items/ammo/prox_mines/tris',
    'power': 'items/keys/power/tris',
    'pack': 'items/sprues/tris',
    'sprue': 'items/sprues/single',
    'mortar': 'items/ammo/mortar/tris',
    'flight': 'objects/mortar/tris',
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def scene_hashes():
    return {p.name: sha(p) for p in sorted(SOURCE.iterdir()) if p.suffix in ('.glb', '.sculta')}


def sandbox_sprues(write=False):
    """Keep the existing Sandbox Assault sprue pack in step with the base game."""
    path = ROOT / 'baseq2/operation-sandbox-assault.pk3'
    names = ('models/items/sprues/tris.md2', 'models/items/sprues/skin.png', 'pics/i_sprues.png')
    sources = {name: (ROOT / 'baseq2' / name).read_bytes() for name in names}
    original, comment = archive_members(path.read_bytes())
    if not set(names).issubset(info.filename for info, _ in original):
        raise ValueError('Sandbox Assault sprue inventory changed')
    raw = updated_archive(original, comment, sources)
    if raw is None:
        return
    if not write:
        raise ValueError('Stale Sandbox Assault sprues. Run build_field_pickups.py')
    updated, _ = archive_members(raw)
    if untouched_fingerprint(updated, names) != untouched_fingerprint(original, names):
        raise ValueError('Unrelated Sandbox Assault content changed')
    atomic_write(path, raw)


def verify():
    manifest = json.loads(MANIFEST.read_text())
    if scene_hashes() != json.loads((SOURCE / 'exports.json').read_text()):
        raise ValueError('Stale Sculta inputs. Run build_field_pickups.py --export-sculta')
    for name, digest in manifest['inputs'].items():
        if sha(HERE / name) != digest:
            raise ValueError('Stale field pickup input: ' + name)
    files = manifest['files']
    expected = {'models/' + path + '.md2' for path in MODELS.values()}
    if {name for name in files if name.endswith('.md2')} != expected:
        raise ValueError('Wrong field pickup inventory')
    for name, digest in files.items():
        path = ROOT / 'baseq2' / name
        if sha(path) != digest:
            raise ValueError('Stale field pickup: ' + name)
        if name.endswith('.md2'):
            raw = path.read_bytes()
            h = struct.unpack_from('<17i', raw)
            skin = raw[h[11]:h[11]+64].split(b'\0')[0].decode('ascii')
            limit = 128 if name.startswith('models/objects/') else 240
            if (h[:2] != (844121161, 8) or h[16] != len(raw) or h[5] != 1 or h[10] != 1
                    or not 0 < h[8] <= limit or skin not in files):
                raise ValueError('Invalid field pickup or shell: ' + name)
    sandbox_sprues()
    print('Verified six field pickups and the finned mortar projectile')


if __name__ == '__main__':
    verify()
