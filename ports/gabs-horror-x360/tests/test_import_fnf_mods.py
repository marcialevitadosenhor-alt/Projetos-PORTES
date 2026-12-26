#!/usr/bin/env python3
"""Unit tests for the offline FNF-to-Xbox mod importer."""
import json
import pathlib
import struct
import sys
import tempfile
import unittest
import zipfile
from unittest import mock

TOOLS = pathlib.Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import import_fnf_mods as importer


def make_ima_wav():
    block = bytes(256)
    fmt = struct.pack("<HHIIHHH", 0x11, 2, 48000, 24000, 256, 4, 2) + struct.pack("<H", 505)
    chunks = b"fmt " + struct.pack("<I", len(fmt)) + fmt
    chunks += b"data" + struct.pack("<I", len(block)) + block
    body = b"WAVE" + chunks
    return b"RIFF" + struct.pack("<I", len(body)) + body


class ImporterTests(unittest.TestCase):
    def test_runtime_wav_profile_is_checked_strictly(self):\n        good = make_ima_wav()\n        self.assertTrue(importer.valid_ima_adpcm_wav(good))\n        self.assertFalse(importer.valid_ima_adpcm_wav(b"RIFF" + bytes(1200)))\n        self.assertFalse(importer.valid_ima_adpcm_wav(good[:-1]))\n\n    def test_chart_conversion_maps_lanes_and_note_types(self):
        source = {
            "song": {
                "song": "Test Song",
                "notes": [{
                    "mustHitSection": True,
                    "sectionNotes": [
                        [1000, 4, 250, "Hurt Note"],
                        [1200, 0, 0, "Static"],
                        [1400, 1, 0, "GF Sing"],
                        [1600, 2, 0, "No Animation"],
                        [1800, 3, 0, "No Anim Note"],
                    ],
                }],
            }
        }
        with tempfile.TemporaryDirectory() as td:
            archive_path = pathlib.Path(td) / "mod.zip"
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr("chart.json", json.dumps(source))
            with zipfile.ZipFile(archive_path) as archive:
                blob, error, meta = importer.extract_chart(archive, "chart.json")
        self.assertIsNone(error)
        self.assertEqual(struct.unpack(">I", blob[4:8])[0], 5)
        first = importer.REC.unpack(blob[8:20])
        second = importer.REC.unpack(blob[20:32])
        third = importer.REC.unpack(blob[32:44])
        fourth = importer.REC.unpack(blob[44:56])
        fifth = importer.REC.unpack(blob[56:68])
        self.assertEqual(first[:5], (1000, 250, 0, 1, 0))
        self.assertEqual(second[:5], (1200, 0, 0, 0, 1))
        self.assertEqual(third[:5], (1400, 0, 1, 5, 1))
        self.assertEqual(fourth[:5], (1600, 0, 2, 6, 1))
        self.assertEqual(fifth[:5], (1800, 0, 3, 6, 1))
        self.assertEqual(meta["unsupported_note_types"], ["Static"])
        self.assertEqual(meta["custom_note_types"]["Static"], 1)
        self.assertEqual(sum(meta["custom_note_types"][name] for name in meta["unsupported_note_types"]), 1)

    def test_preconverted_package_preserves_unsupported_note_metadata(self):
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            archive_path = root / "Fanon-converted.zip"
            out = root / "active" / "vs-fanon-chara-v3"
            lines = []
            charts = []
            payloads = {}
            for i in range(13):
                audio, chart = f"audio-{i}", f"chart-{i}"
                lines.append(f"Fanon Chara - Song {i}|{audio}|-1|{chart}")
                raw = b"CHR1" + struct.pack(">I", 1) + importer.REC.pack(1000, 0, 0, 0, 1)
                payloads[audio + ".wav"] = make_ima_wav()
                payloads[chart + ".chr"] = raw
                item = {
                    "id": chart,
                    "status": "ready-with-unsupported-note-types" if i == 0 else "ready-for-catalog",
                    "chart": chart + ".chr",
                    "audio": audio + ".wav",
                    "note_count": 1,
                    "custom_note_types": {"Static": 1} if i == 0 else {},
                    "unsupported_note_types": ["Static"] if i == 0 else [],
                    "unsupported_note_count": 1 if i == 0 else 0,
                }
                charts.append(item)
            technical_manifest = {
                "format": "GABS_MODS_V1",
                "note_format": "CHR1",
                "record_bytes": importer.REC.size,
                "mods": [{"id": "fanon-chara", "charts": charts}],
                "converted_chart_count": 13,
            }
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr("songs.txt", "\n".join(lines) + "\n")
                archive.writestr("mods_manifest.json", json.dumps(technical_manifest))
                for name, data in payloads.items():
                    archive.writestr(name, data)
            with mock.patch.object(sys, "argv", [
                "import_fnf_mods.py", "--chara", str(archive_path), "--out", str(out),
            ]):
                importer.main()
            result = json.loads((out / "mods_manifest.json").read_text())
            first = result["mods"][0]["charts"][0]
            self.assertEqual(first["status"], "ready-with-unsupported-note-types")
            self.assertEqual(first["unsupported_note_types"], ["Static"])
            self.assertEqual(first["unsupported_note_count"], 1)

    def test_full_import_writes_runtime_folder_manifest(self):
        chart = {
            "song": {
                "song": "Test Song",
                "notes": [{
                    "mustHitSection": True,
                    "sectionNotes": [[1000, 0, 0, "Static"]],
                }],
            }
        }
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            archive_path = root / "Fanon.zip"
            out = root / "active" / "vs-fanon-chara-v3"
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr(
                    "mods/Vs FanonCharaV3/data/week1/Test.json",
                    json.dumps(chart),
                )
                archive.writestr(
                    "mods/Vs FanonCharaV3/songs/week1/Inst.ogg",
                    b"fake ogg input",
                )

            def fake_ffmpeg(command, capture_output, text):
                pathlib.Path(command[-1]).write_bytes(make_ima_wav())
                return mock.Mock(returncode=0, stderr="")

            with mock.patch.object(sys, "argv", [
                "import_fnf_mods.py", "--chara", str(archive_path),
                "--out", str(out),
            ]), mock.patch.object(importer.subprocess, "run", side_effect=fake_ffmpeg):
                importer.main()

            manifest = json.loads((out / "mods_manifest.json").read_text())
            songs = (out / "songs.txt").read_text().splitlines()
            self.assertEqual(manifest["converted_chart_count"], 1)
            chart_meta = manifest["mods"][0]["charts"][0]
            self.assertEqual(chart_meta["status"], "ready-with-unsupported-note-types")
            self.assertEqual(chart_meta["unsupported_note_count"], 1)
            self.assertEqual(chart_meta["unsupported_note_types"], ["Static"])
            self.assertEqual(len(songs), 1)
            fields = songs[0].split("|")
            self.assertEqual(len(fields), 4)
            self.assertEqual(fields[2], "-1")
            self.assertTrue((out / (fields[1] + ".chr")).is_file())
            self.assertTrue((out / (fields[1] + ".wav")).is_file())


if __name__ == "__main__":
    unittest.main()
