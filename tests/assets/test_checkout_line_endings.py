#!/usr/bin/env python3
"""Text files must check out byte-identical whatever a client's autocrlf setting is."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
# Git for Windows defaults to autocrlf=true.
WINDOWS_GIT = ['git', '-c', 'core.autocrlf=true', '-c', 'core.eol=crlf']


@unittest.skipUnless((ROOT / '.git').exists(), 'needs a Git checkout')
class CheckoutLineEndingTests(unittest.TestCase):
    def test_windows_checkout_keeps_text_files_identical_to_the_index(self):
        listing = subprocess.run(['git', 'ls-files', '-z', '--eol'], cwd=ROOT,
                                 capture_output=True, check=True).stdout
        entries = [entry.partition(b'\t') for entry in listing.split(b'\0')]
        # An i/lf blob holds no CR at all, so a checkout without CR is byte-identical.
        # Files whose attributes ask for eol=crlf are meant to change.
        text = [path for stats, _, path in entries if stats.split()[:1] == [b'i/lf']
                and b'eol=crlf' not in stats.rpartition(b'attr/')[2].split()]
        self.assertTrue(text, 'no text files found in the index')
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            subprocess.run(WINDOWS_GIT + ['checkout-index', '--prefix', root.as_posix() + '/',
                                          '-z', '--stdin'],
                           cwd=ROOT, input=b'\0'.join(text) + b'\0', check=True)
            converted = [os.fsdecode(path) for path in text
                         if b'\r' in (root / os.fsdecode(path)).read_bytes()]
        self.assertEqual(len(converted), 0, f'{len(converted)} of {len(text)} text files gained CR, '
                                            f'e.g. {converted[:3]}')


if __name__ == '__main__':
    unittest.main(verbosity=2)
