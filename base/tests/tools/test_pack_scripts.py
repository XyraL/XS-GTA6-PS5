import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))

import pack_scripts  # noqa: E402


def installer(before: bytes = b"code", after: bytes = b"more") -> bytes:
    room = pack_scripts.HEADER.pack(pack_scripts.MAGIC, 0, 1) + bytes(pack_scripts.MOST_TEXT)
    return before + room + after


class PackScripts(unittest.TestCase):
    def test_scripts_follow_each_other(self) -> None:
        content = pack_scripts.pack([("a.lua", b"x"), ("b c.lua", b"")])
        self.assertEqual(content[:16], b"OL SCRIPT PACK 1")
        self.assertEqual(struct.unpack_from("<II", content, 16), (2, len(content) - 24))
        self.assertEqual(content[24:], b"a.lua\0\x01\0\0\0xb c.lua\0\0\0\0\0")

    def test_nothing_else_changes(self) -> None:
        empty = installer()
        full = pack_scripts.fill(empty, pack_scripts.pack([("a.lua", b"x" * 1000)]))
        self.assertEqual(len(full), len(empty))
        self.assertTrue(full.startswith(b"code" + pack_scripts.MAGIC))
        self.assertTrue(full.endswith(b"\0more"))
        self.assertEqual(pack_scripts.fill(full, pack_scripts.pack([("a.lua", b"")]))[:4], b"code")

    def test_names_stay_in_the_folder(self) -> None:
        for name in ("../a.lua", "a/b.lua", ".lua", ".a.lua", "a.txt", "a\n.lua", "a" * 60 + ".lua"):
            with self.assertRaises(ValueError, msg=name):
                pack_scripts.pack([(name, b"")])

    def test_too_much_is_refused(self) -> None:
        with self.assertRaises(ValueError):
            pack_scripts.pack([])
        with self.assertRaises(ValueError):
            pack_scripts.pack([("a.lua", bytes(0x40001))])
        with self.assertRaises(ValueError):
            pack_scripts.pack([(f"{i}.lua", bytes(0x20000)) for i in range(3)])
        with self.assertRaises(ValueError):
            pack_scripts.pack([("a.lua", b"\x1bLuaT")])

    def test_only_the_installer_is_filled(self) -> None:
        content = pack_scripts.pack([("a.lua", b"")])
        for data in (b"", installer() + installer(), installer(after=b"")[:-1]):
            with self.assertRaises(ValueError):
                pack_scripts.fill(data, content)


if __name__ == "__main__":
    unittest.main()
