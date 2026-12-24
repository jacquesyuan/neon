from __future__ import annotations

import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parent))

from PySide6.QtWidgets import QApplication

import editor as editor_mod
from editor import EditorWindow

HERE = Path(__file__).resolve().parent
CLI = os.environ.get("NEON_TEST_CLI", str(HERE.parents[1] / "build" / "dev" / "neon"))

SCENE = {
    "format": "neon.scene", "version": 1, "name": "Three",
    "entities": [
        {"handle": "1", "name": "a", "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}},
        {"handle": "2", "name": "b", "transform": {"position": [3, 0, 1], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}},
    ],
}


class Editor3DTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory(prefix="neon-editor3d-")
        self.dir = Path(self.tmp.name)
        self.scene_path = self.dir / "t.scene.json"
        self.scene_path.write_text(json.dumps(SCENE), encoding="utf-8")
        self.window = EditorWindow(CLI, self.dir)
        self.window.load_scene(self.scene_path)

    def tearDown(self) -> None:
        self.window._dirty = False  # avoid the discard prompt on close
        self.window.runner.stop()
        self.window.close()
        self.tmp.cleanup()

    def test_3d_is_default_tab_and_loads_entities(self) -> None:
        self.assertIs(self.window.tabs.currentWidget(), self.window.view3d)
        self.assertEqual(self.window.entity_count.text(), "2")

    def test_properties_edit_is_undoable_and_saved(self) -> None:
        self.window._select_entity("2")
        self.window.properties.pos_x.setValue(9.0)
        self.window.properties._apply()
        self.assertEqual(self.window._find_entity("2")["transform"]["position"][0], 9.0)
        self.assertTrue(self.window._dirty)
        self.window.undo()
        self.assertEqual(self.window._find_entity("2")["transform"]["position"][0], 3.0)
        self.window.redo()
        self.assertEqual(self.window._find_entity("2")["transform"]["position"][0], 9.0)
        self.window.save_scene()
        saved = json.loads(self.scene_path.read_text())
        self.assertEqual(saved["entities"][1]["transform"]["position"][0], 9.0)
        self.assertFalse(self.window._dirty)

    def test_3d_drag_move_is_committed_as_one_undo_step(self) -> None:
        self.window._on_entity_moved("1", 2.0, 0.0, -2.0)
        self.assertEqual(self.window._find_entity("1")["transform"]["position"], [2.0, 0.0, -2.0])
        self.window.undo()
        self.assertEqual(self.window._find_entity("1")["transform"]["position"], [0, 0, 0])

    def test_add_and_delete_entity(self) -> None:
        self.window._on_entity_added(5.0, 5.0)
        self.assertEqual(len(self.window._scene_data["entities"]), 3)
        self.window.view3d.select(None)
        self.window._select_entity(self.window._scene_data["entities"][-1]["handle"])
        self.window.delete_selected()
        self.assertEqual(len(self.window._scene_data["entities"]), 2)

    def test_external_edit_reloads_when_clean(self) -> None:
        changed = dict(SCENE)
        changed["name"] = "Edited by agent"
        tmp = self.scene_path.with_suffix(".tmp")
        tmp.write_text(json.dumps(changed), encoding="utf-8")
        os.replace(tmp, self.scene_path)  # atomic replace, like the MCP server does
        self.window._on_file_changed(str(self.scene_path))
        self.assertEqual(self.window.scene_name.text(), "Edited by agent")
        self.assertFalse(self.window._dirty)

    def test_external_edit_does_not_clobber_unsaved_work(self) -> None:
        self.window._on_entity_added(1.0, 1.0)
        changed = dict(SCENE)
        changed["name"] = "External"
        self.scene_path.write_text(json.dumps(changed), encoding="utf-8")
        self.window._on_file_changed(str(self.scene_path))
        self.assertNotEqual(self.window.scene_name.text(), "External")
        self.assertTrue(self.window._dirty)

    def test_typing_in_name_field_is_not_hijacked_by_shortcuts(self) -> None:
        # Single-letter shortcuts must not exist on the window (they would eat typed text).
        for action in self.window.actions():
            self.assertNotEqual(action.shortcut().toString(), "F")
            self.assertNotEqual(action.shortcut().toString(), "Home")


if __name__ == "__main__":
    unittest.main()
