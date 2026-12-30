"""Check both configuration stages without fetching upstream or touching a radio."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import prepare


class ConfigTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name)
        self.tree = self.path / "MeshCore"
        self.tree.mkdir()
        (self.path / "platformio.template.ini").write_bytes((prepare.ROOT / "platformio.template.ini").read_bytes())
        ctx = patch.multiple(prepare, ROOT=self.path, TREE=self.tree)
        ctx.start()
        self.addCleanup(ctx.stop)

    def test_two_stages(self):
        ini = self.tree / "platformio.local.ini"
        prepare.configure("923.125", "")
        self.assertNotIn("[env:MeshTalk_T1000E_tracker_ble]", ini.read_text())
        secret = (self.path / ".local/admin.txt").read_text()
        self.assertIn(secret, (self.tree / "meshtalk-repeater.h").read_text())
        prepare.configure("923.125", "ab" * 32)
        self.assertIn("AB" * 32, ini.read_text())
        self.assertNotIn("@GATEWAY@", ini.read_text())
        self.assertEqual((self.path / ".local/admin.txt").read_text(), secret)
        self.assertIn("[env:MeshTalk_T1000E_tracker_ble]", ini.read_text())
        self.assertEqual(ini.read_text().count("-D LORA_FREQ=923.125"), 2)

    def test_reject_bad_settings(self):
        for freq, key in [("foo", ""), ("923.125", "z"*64), ("923.125", "00"*32), ("923.125", "abcd")]:
            with self.assertRaises(ValueError):
                prepare.configure(freq, key)
