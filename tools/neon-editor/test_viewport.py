from __future__ import annotations

import os
import sys
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parent))

from PySide6.QtWidgets import QApplication

from properties import PropertiesPanel
from viewport import SceneViewport

ENTITIES = [
    {"handle": "1", "name": "a", "transform": {"position": [1, 0, 2], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}},
    {"handle": "2", "name": "b", "transform": {"position": [-3, 0, 0.5], "rotation": [0, 0, 0, 1], "scale": [2, 2, 2]}},
]


class ViewportTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.app = QApplication.instance() or QApplication([])

    def test_set_entities_and_select(self) -> None:
        view = SceneViewport()
        self.assertEqual(view.set_entities(ENTITIES), 2)
        view.select("2")
        self.assertEqual(view.selected_handle, "2")
        view.select(None)
        self.assertIsNone(view.selected_handle)

    def test_malformed_entities_are_skipped_not_fatal(self) -> None:
        view = SceneViewport()
        count = view.set_entities([None, "x", {"handle": "9", "transform": {"position": ["bad"]}}])
        self.assertEqual(count, 1)

    def test_properties_round_trip(self) -> None:
        panel = PropertiesPanel()
        got: list = []
        panel.entity_changed.connect(lambda h, e: got.append((h, e)))
        panel.set_entity("1", ENTITIES[0])
        panel.pos_x.setValue(4.5)
        panel._apply()
        handle, entity = got[0]
        self.assertEqual(handle, "1")
        self.assertEqual(entity["transform"]["position"][0], 4.5)
        self.assertEqual(entity["transform"]["rotation"], [0.0, 0.0, 0.0, 1.0])


if __name__ == "__main__":
    unittest.main()
