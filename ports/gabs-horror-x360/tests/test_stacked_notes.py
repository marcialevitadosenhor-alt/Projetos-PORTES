import io
import json
import struct
import sys
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import import_fnf_mods as m


class StackedNotes(unittest.TestCase):
    def test_stacked_notes_become_one_keeping_longest_hold(self):
        chart = {"song": {"notes": [{"mustHitSection": True, "sectionNotes": [
            [1000, 0, 0], [1000, 0, 300], [1000, 0, 0], [1000, 1, 0], [1000, 4, 0]]}]}}
        data = json.dumps(chart).encode()
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w") as z:
            z.writestr("c.json", data)
        with zipfile.ZipFile(buf) as z:
            blob = m.extract_chart(z, "c.json")[0]
        self.assertEqual(struct.unpack(">I", blob[4:8])[0], 3)
        self.assertIn(300, [m.REC.unpack(blob[8 + i * m.REC.size:8 + (i + 1) * m.REC.size])[1] for i in range(3)])


if __name__ == "__main__":
    unittest.main()
