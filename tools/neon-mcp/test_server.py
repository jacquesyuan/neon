from __future__ import annotations

import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
CLI = Path(os.environ.get("NEON_TEST_CLI", HERE.parents[1] / "build" / "dev" / "neon"))


class NeonMcpTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory(prefix="neon-mcp-test-")
        os.environ["NEON_PROJECT_DIR"] = self.tmp.name
        os.environ["NEON_CLI"] = str(CLI)
        import importlib
        import server
        self.server = importlib.reload(server)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_version_and_doctor(self) -> None:
        self.assertTrue(self.server.engine_version()["ok"])
        doctor = self.server.doctor()
        self.assertTrue(doctor["ok"])
        self.assertIn("gpu_status", doctor["data"])

    def test_scene_lifecycle(self) -> None:
        s = self.server
        self.assertTrue(s.scene_create("Demo", "demo.scene.json")["ok"])
        added = s.scene_add_entity("demo.scene.json", "crate", position=[1, 0, 2])
        self.assertTrue(added["ok"], added)
        self.assertEqual(added["entity"]["transform"]["position"], [1.0, 0.0, 2.0])
        handle = added["entity"]["handle"]
        moved = s.scene_set_entity_transform("demo.scene.json", handle, position=[5, 0, -1], scale=[2, 2, 2])
        self.assertTrue(moved["ok"], moved)
        inspected = s.scene_inspect("demo.scene.json")
        self.assertEqual(inspected["entity_count"], 2)
        ent = [e for e in inspected["entities"] if e["handle"] == handle][0]
        self.assertEqual(ent["transform"]["position"], [5.0, 0.0, -1.0])
        self.assertEqual(ent["transform"]["scale"], [2.0, 2.0, 2.0])
        self.assertTrue(s.scene_validate("demo.scene.json")["ok"])
        self.assertTrue(s.scene_remove_entity("demo.scene.json", handle)["ok"])
        self.assertEqual(s.scene_inspect("demo.scene.json")["entity_count"], 1)

    def test_rejects_paths_outside_project(self) -> None:
        with self.assertRaises(ValueError):
            self.server.scene_validate("../../etc/passwd")

    def test_rejects_non_finite_values(self) -> None:
        self.server.scene_create("X", "x.scene.json")
        with self.assertRaises(ValueError):
            self.server.scene_add_entity("x.scene.json", "bad", position=[float("nan"), 0, 0])

    def test_invalid_edit_leaves_file_unchanged(self) -> None:
        s = self.server
        s.scene_create("Keep", "keep.scene.json")
        before = (Path(self.tmp.name) / "keep.scene.json").read_text()
        target = Path(self.tmp.name) / "keep.scene.json"
        # Corrupt the scene's format so the engine rejects the rewritten file.
        data = json.loads(before)
        data["format"] = "wrong"
        result = s._write_scene_validated(target, data)
        self.assertFalse(result["ok"])
        self.assertEqual(target.read_text(), before)

    def test_audio_test_writes_wav_in_project(self) -> None:
        result = self.server.audio_test(seconds=0.1)
        self.assertTrue(result["ok"], result)
        self.assertTrue((Path(self.tmp.name) / "neon-mcp-audio.wav").is_file())


if __name__ == "__main__":
    unittest.main()


class NeonMcpExtraTest(NeonMcpTest):
    def test_rename_and_list_scenes(self) -> None:
        s = self.server
        s.scene_create("Named", "sub/named.scene.json")
        added = s.scene_add_entity("sub/named.scene.json", "old")
        renamed = s.scene_set_entity_name("sub/named.scene.json", added["entity"]["handle"], "new")
        self.assertTrue(renamed["ok"], renamed)
        self.assertEqual(renamed["entity"]["name"], "new")
        self.assertFalse(s.scene_set_entity_name("sub/named.scene.json", "1", "bad\x07")["ok"])
        listing = s.project_list_scenes()
        self.assertIn("sub/named.scene.json", listing["scenes"])

    def test_main_rejects_bad_transport(self) -> None:
        import server
        with self.assertRaises(SystemExit):
            server.main(["--transport", "carrier-pigeon"])
