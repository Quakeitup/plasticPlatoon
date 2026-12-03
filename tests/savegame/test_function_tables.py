#!/usr/bin/env python3
"""Every callback the game stores in a saved field must be in the savegame tables.

WriteField1 turns a function pointer into its name through gamefunc_list.h and
a monster move through gamemmove_list.h. A callback missing there aborts every
save and every level change (which writes the level file, also in deathmatch)
with "WriteField1: function not in list, can't save game" while an entity using
it exists.

The fields come from savegame/tables/fields.h (F_FUNCTION and F_MMOVE rows).
Functions handed to Move_Calc/AngleMove_Calc end up in moveinfo.endfunc.
"""

import pathlib
import re
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
GAME = ROOT / "src" / "game"
TABLES = GAME / "savegame" / "tables"


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def game_sources():
    return {path: strip_comments(path.read_text(encoding="utf-8", errors="replace"))
            for path in sorted(GAME.rglob("*.c"))}


def listed(name):
    return set(re.findall(r'^\{"(\w+)",', (TABLES / name).read_text(), re.M))


def saved_fields(kind):
    text = (TABLES / "fields.h").read_text()
    return {path.split(".")[-1]
            for path, field_kind in re.findall(r'FOFS\(([\w.]+)\),\s*(F_\w+)', text)
            if field_kind == kind}


def defined_functions(sources):
    names = set()
    for text in sources.values():
        # Yamagi style: the return type on the line before the name.
        names.update(re.findall(r"^(\w+)\s*\([^;{]*\)\s*\{", text, re.M))
        names.update(re.findall(r"^(?:static\s+)?[\w\s\*]+?\b(\w+)\s*\([^;{]*\)\s*\{", text, re.M))
    return names


def stored_functions(sources):
    fields = "|".join(sorted(saved_fields("F_FUNCTION")))
    assign = re.compile(r"(?:->|\.)(?:%s)\s*=(?!=)\s*([^;]+);" % fields)
    movers = re.compile(r"\b(?:Move_Calc\s*\([^;]*,|AngleMove_Calc\s*\([^,;]*,)\s*(\w+)\s*\)")
    functions = defined_functions(sources)
    found = {}
    for path, text in sources.items():
        for match in assign.finditer(text):
            for name in re.findall(r"\b[A-Za-z_]\w*\b", match.group(1)):
                if name in functions:
                    found.setdefault(name, path.relative_to(ROOT))
        for match in movers.finditer(text):
            if match.group(1) in functions:
                found.setdefault(match.group(1), path.relative_to(ROOT))
    return found


def stored_moves(sources):
    moves = set()
    for text in sources.values():
        moves.update(re.findall(r"\bmmove_t\s+(\w+)\s*=", text))
    found = {}
    for path, text in sources.items():
        for name in re.findall(r"&\s*(\w+)", text):
            if name in moves:
                found.setdefault(name, path.relative_to(ROOT))
    return found


class SavegameFunctionTables(unittest.TestCase):
    def setUp(self):
        self.sources = game_sources()

    def test_stored_functions_are_listed(self):
        table = listed("gamefunc_list.h")
        missing = {name: str(where) for name, where in stored_functions(self.sources).items()
                   if name not in table}
        self.assertEqual(missing, {}, "add these to gamefunc_decs.h and gamefunc_list.h")

    def test_used_monster_moves_are_listed(self):
        table = listed("gamemmove_list.h")
        missing = {name: str(where) for name, where in stored_moves(self.sources).items()
                   if name not in table}
        self.assertEqual(missing, {}, "add these to gamemmove_decs.h and gamemmove_list.h")

    def test_scan_sees_the_callback_fields(self):
        # Guards the scanner itself: a parse failure must not pass silently.
        self.assertIn("think", saved_fields("F_FUNCTION"))
        self.assertIn("endfunc", saved_fields("F_FUNCTION"))
        self.assertIn("ProximityMine_Think", stored_functions(self.sources))
        self.assertIn("door_hit_top", stored_functions(self.sources))


if __name__ == "__main__":
    sys.exit(unittest.main())
