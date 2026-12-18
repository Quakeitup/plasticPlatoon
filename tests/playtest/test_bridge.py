#!/usr/bin/env python3
"""Exercise the playtest launcher with a fake game and CLIs, entirely offline."""
import base64
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SESSION = "14c748d5-86e0-47b1-83e9-4ab53da74a22"

# The fake game exits immediately, leaving the launcher to finish submitted work.
GAME = r'''
import os, sys
from pathlib import Path
folder = Path(os.environ["PP_PLAYTEST_DIR"])
assert folder.is_absolute() and not folder.stat().st_mode & 0o077
assert os.environ["PP_PLAYTEST_AGENT"] in ("codex", "claude")
assert sys.argv[1:] == ["-portable", "-datadir", os.getcwd(), "+map", "pp_ant_test"]
for batch, count in enumerate(sys.stdin.read().split(), 1):
    for index in range(1, 5):
        stem = folder / f"{batch}-{index}"
        stem.with_suffix(".txt").write_text(f"Map: pp_ant_test\nNote: $(touch unsafe) {batch}-{index}\n")
        stem.with_suffix(".png").write_bytes(b"\x89PNG\r\n\x1a\n" + stem.name.encode())
    if count != "unsent":
        (folder / f"{batch}.send").write_text(count + "\n")
'''

CLI = r'''
import json, os, sys
from pathlib import Path
assert "PP_PLAYTEST_DIR" not in os.environ
with open("calls", "a") as f:
    print(json.dumps([sys.argv[1:], sys.stdin.read()]), file=f)
print("secret diagnostic", file=sys.stderr)
if os.environ.get("FAIL"):
    print("secret output")
    sys.exit(1)
def emit(**data):
    print(json.dumps(data))
if Path(sys.argv[0]).name == "codex":
    emit(type="thread.started", thread_id=SESSION)
    emit(type="item.completed", item=dict(type="agent_message", text="internal progress"))
    emit(type="item.completed", item=dict(type="agent_message", text="Fixed\n\x1bHUD"))
    emit(type="turn.completed")
else:
    emit(type="result", session_id=SESSION, subtype="success", result="Updated menus")
'''


@unittest.skipIf(os.name == "nt", "fake executables use POSIX shebangs")
class BridgeTest(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory(prefix="playtest with spaces ")
        self.addCleanup(workspace.cleanup)
        self.root = root = Path(workspace.name)
        (root / "tools").mkdir()
        (root / "debug/baseq2").mkdir(parents=True)
        (root / "debug/baseq2/plastic-platoon.pk3").touch()
        self.launcher = shutil.copy(ROOT / "tools/playtest.py", root / "tools")
        for name, script in [("debug/quake2", GAME), ("codex", CLI), ("claude", CLI)]:
            path = root / name
            path.write_text(f"#!{sys.executable}\nSESSION = {SESSION!r}\n" + script)
            path.chmod(0o700)

    def launch(self, batches, *args, fail=False):
        # Only fake executables are on PATH. Never inherit live credentials.
        result = subprocess.run([sys.executable, self.launcher, *args, "--", "+map", "pp_ant_test"],
                                env={"PATH": str(self.root), "FAIL": "yes" if fail else ""},
                                cwd=self.root, input=batches, text=True, timeout=10,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertNotIn("secret", result.stdout)
        self.assertNotIn("internal progress", result.stdout)
        self.assertFalse((self.root / "unsafe").exists())
        self.folder, = (self.root / "build/playtest").iterdir()
        calls = self.root / "calls"
        return [json.loads(row) for row in calls.read_text().splitlines()] if calls.exists() else []

    def test_codex_batches_resume_and_ignore_unsubmitted(self):
        first, second = self.launch("2 1 unsent")
        args, prompt = first
        self.assertEqual(args, ["exec", "--sandbox", "workspace-write", "--json", "--image",
                                str(self.folder / "1-1.png"), "--image", str(self.folder / "1-2.png"),
                                "--", "-"])
        self.assertIn("pp_ant_test", prompt)
        self.assertIn("$(touch unsafe) 1-2", prompt)
        self.assertNotIn("1-3", prompt)
        self.assertIn("resume", second[0])
        self.assertEqual(second[0][-2:], [SESSION, "-"])
        self.assertIn("$(touch unsafe) 2-1", second[1])
        self.assertEqual((self.folder / "session.txt").read_text().strip(), SESSION)
        for batch in (1, 2):
            self.assertEqual((self.folder / f"{batch}.reply").read_text(), "Fixed HUD")
        self.assertFalse((self.folder / "3.reply").exists())

    def test_claude_existing_session_attaches_each_image(self):
        (args, body), = self.launch("4", "--agent", "claude", "--session", SESSION)
        self.assertEqual(args[-2:], ["--resume", SESSION])
        self.assertIn("acceptEdits", args)
        blocks = json.loads(body)["message"]["content"]
        self.assertEqual(len(blocks), 5)
        for index, image in enumerate(blocks[:-1], 1):
            self.assertEqual(base64.b64decode(image["source"]["data"]),
                             (self.folder / f"1-{index}.png").read_bytes())
        self.assertIn("$(touch unsafe) 1-4", blocks[-1]["text"])
        self.assertEqual((self.folder / "1.reply").read_text(), "Updated menus")

    def test_invalid_batches_never_run_cli(self):
        self.assertEqual(self.launch("0 5 nonsense unsent"), [])
        for batch in (1, 2, 3):
            self.assertTrue((self.folder / f"{batch}.reply").read_text().startswith("Error:"))

    def test_marked_attachment_keeps_the_clean_frame(self):
        read_batch = runpy.run_path(self.launcher)["read_batch"]
        image = self.root / "1-1.png"
        Image.new("RGB", (80, 60), "white").save(image)
        original = image.read_bytes()
        (self.root / "1.send").write_text("1")
        note = self.root / "1-1.txt"
        note.write_text("Map: test\nFocus: 10 15 50 35\nNote: clipping\n")
        images, prompt = read_batch(self.root, 1)
        self.assertEqual(image.read_bytes(), original)
        self.assertIn("10 15 50 35", prompt)
        with Image.open(images[0]) as marked:
            self.assertEqual(marked.getpixel((9, 16)), (255, 255, 0))
        note.write_text("Map: test\nFocus: 0 0 1000 1000\nNote: invalid\n")
        with self.assertRaises(ValueError):
            read_batch(self.root, 1)

    def test_agent_failures_are_reported_without_raw_output(self):
        self.launch("1", fail=True)
        reply = (self.folder / "1.reply").read_text()
        self.assertTrue(reply.startswith("Error:"))
        self.assertNotIn("secret", reply)
        self.assertFalse((self.folder / "session.txt").exists())

    def test_reject_invalid_session_before_launch(self):
        result = subprocess.run([sys.executable, self.launcher, "--session", "latest"],
                                env={"PATH": str(self.root)}, capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 2)
        self.assertFalse((self.root / "build/playtest").exists())


if __name__ == "__main__":
    unittest.main()
