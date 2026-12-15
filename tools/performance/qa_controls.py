"""Private file-driven controls shared by isolated visual capture tools."""
from pathlib import Path
import json
import re
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]


def compile_controls(source, output, extra_sources=(), defines=()):
    library = output / 'controls.so'
    flags = subprocess.check_output(['pkg-config', '--cflags', 'sdl2'], text=True).split()
    subprocess.run(['cc', '-shared', '-fPIC', '-O2', '-D_DEFAULT_SOURCE',
                    '-DYQ2ARCH="test"', '-DYQ2OSTYPE="test"', *flags,
                    *('-D' + value for value in defines),
                    str(ROOT / 'tests/input/color_variants_runtime.c'),
                    str(ROOT / 'tests/input/color_variants_game.c'),
                    *(str(path) for path in extra_sources),
                    '-ldl', '-o', str(library)], check=True)
    environment = {}
    groups = [('PP_COLOR_', source / 'quake2',
               ['cl', 'cls', 'svs', 'ge', 'maxclients', 'Cmd_TokenizeString',
                'Info_SetValueForKey', 'SS_GetSlot', 'Cvar_Set', 'Cbuf_AddText',
                'CL_GetModelADSBlend', 'pp_viewmodel_recoil', 'R_RegisterModel', 're']),
              ('PP_COLOR_GAME_', source / 'baseq2/game.so',
               ['FindItem', 'ChangeWeapon', 'itemlist', 'gi', 'level'])]
    if 'PP_BOSS_QA' in defines:
        groups[1][2].extend(['T_Damage', 'boss2_move_attack_rocket'])
    if 'PP_ADS_RECOIL_QA' in defines:
        groups[0][2].extend(['ss_state','pp_viewmodel_muzzle_seq'])
    for prefix, path, names in groups:
        symbols = subprocess.check_output(['nm', str(path)], text=True)
        for name in names:
            found = re.search(r'^([0-9a-fA-F]+) [a-zA-Z] ' + name + r'$', symbols, re.M)
            if not found:
                raise RuntimeError('Missing QA symbol: ' + name)
            environment[prefix + name] = found[1]
    return library, environment


class FileControls:
    def __init__(self, path, log, process, *, timeout=30, interval=.04):
        self.path, self.log, self.process = path, log, process
        self.timeout, self.interval = timeout, interval
        self.serial = 0

    def action(self, command):
        with self.path.open('a') as handle:
            handle.write(command + '\n')

    def console(self, command):
        self.action('console ' + command)

    def wait(self, check, label, timeout=None):
        deadline = time.monotonic() + (self.timeout if timeout is None else timeout)
        while time.monotonic() < deadline:
            result = check()
            if result:
                return result
            if self.process.poll() is not None:
                raise RuntimeError('Engine exited before ' + label)
            time.sleep(self.interval)
        raise RuntimeError('Timed out waiting for ' + label)

    def wait_record(self, marker, label, start, timeout=None):
        """Read a response from an append-only console log, including split writes."""
        prefix = marker.encode()
        with self.log.open('rb') as stream:
            stream.seek(start)

            def read():
                while True:
                    pos = stream.tell()
                    line = stream.readline()
                    if not line.endswith(b'\n'):
                        # The engine prints a single JSON record in several writes.
                        stream.seek(pos)
                        return None
                    if prefix not in line:
                        continue
                    try:
                        item = json.loads(line.split(prefix, 1)[1].decode(errors='replace'))
                    except json.JSONDecodeError:
                        continue
                    if isinstance(item, dict) and item.get('label') == label:
                        return item

            return self.wait(read, label, timeout)

    def record(self, command, marker, label=None, timeout=None):
        self.serial += 1
        label = label or ('qa-' + str(self.serial))
        # Capture the offset before issuing the command. A reused label must
        # resolve to the new response even when the engine answers at once.
        start = self.log.stat().st_size
        self.action(command + ' ' + label)
        return self.wait_record(marker, label, start, timeout)

    def state(self, label=None):
        return self.record('state', 'PP_COLOR_STATE ', label)
