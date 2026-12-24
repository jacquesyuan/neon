from __future__ import annotations

import os
import sys
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parent))

from PySide6.QtCore import QPointF, Qt
from PySide6.QtGui import QMouseEvent
from PySide6.QtWidgets import QApplication

from scene3d import Projector
from viewport3d import Scene3DView

SCENE = [
    {"handle": "1", "name": "crate", "transform": {"position": [0, 0.5, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}},
    {"handle": "2", "name": "pillar", "transform": {"position": [4, 1.5, 3], "rotation": [0, 0, 0, 1], "scale": [1, 3, 1]}},
]


def mouse(kind, pos, button=Qt.MouseButton.LeftButton, mods=Qt.KeyboardModifier.NoModifier):
    buttons = button if kind != QMouseEvent.Type.MouseButtonRelease else Qt.MouseButton.NoButton
    return QMouseEvent(kind, QPointF(*pos), QPointF(*pos), button, buttons, mods)


class Viewport3DTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self) -> None:
        self.view = Scene3DView()
        self.view.resize(800, 600)
        self.view.set_entities(SCENE)
        self.view.frame_all()

    def screen_of(self, point):
        proj = Projector.for_camera(self.view.camera, self.view.width(), self.view.height())
        sx, sy, _ = proj.project(point)
        return sx, sy

    def test_click_selects_entity_under_cursor(self) -> None:
        got = []
        self.view.entity_selected.connect(got.append)
        sx, sy = self.screen_of((0.0, 0.5, 0.0))
        self.view.mousePressEvent(mouse(QMouseEvent.Type.MouseButtonPress, (sx, sy)))
        self.view.mouseReleaseEvent(mouse(QMouseEvent.Type.MouseButtonRelease, (sx, sy)))
        self.assertEqual(got, ["1"])
        self.assertEqual(self.view.selected_handle, "1")

    def test_click_on_empty_space_deselects(self) -> None:
        self.view.select("1")
        self.view.mousePressEvent(mouse(QMouseEvent.Type.MouseButtonPress, (5, 5)))
        self.view.mouseReleaseEvent(mouse(QMouseEvent.Type.MouseButtonRelease, (5, 5)))
        self.assertIsNone(self.view.selected_handle)

    def test_drag_moves_entity_on_ground_and_emits_once(self) -> None:
        moved = []
        self.view.entity_moved.connect(lambda h, x, y, z: moved.append((h, x, y, z)))
        sx, sy = self.screen_of((0.0, 0.5, 0.0))
        self.view.mousePressEvent(mouse(QMouseEvent.Type.MouseButtonPress, (sx, sy)))
        # Drag toward the right; the ground hit moves in +X (the camera looks along -Z-ish).
        for step in range(1, 6):
            self.view.mouseMoveEvent(mouse(QMouseEvent.Type.MouseMove, (sx + step * 10, sy)))
        self.view.mouseReleaseEvent(mouse(QMouseEvent.Type.MouseButtonRelease, (sx + 50, sy)))
        self.assertEqual(len(moved), 1)
        handle, x, y, z = moved[0]
        self.assertEqual(handle, "1")
        self.assertGreater(abs(x) + abs(z), 0.1)
        self.assertAlmostEqual(y, 0.5)  # ground drag keeps height

    def test_shift_drag_changes_height_only(self) -> None:
        moved = []
        self.view.entity_moved.connect(lambda h, x, y, z: moved.append((x, y, z)))
        sx, sy = self.screen_of((0.0, 0.5, 0.0))
        shift = Qt.KeyboardModifier.ShiftModifier
        self.view.mousePressEvent(mouse(QMouseEvent.Type.MouseButtonPress, (sx, sy), mods=shift))
        self.view.mouseMoveEvent(mouse(QMouseEvent.Type.MouseMove, (sx, sy - 40), mods=shift))
        self.view.mouseReleaseEvent(mouse(QMouseEvent.Type.MouseButtonRelease, (sx, sy - 40)))
        self.assertEqual(len(moved), 1)
        x, y, z = moved[0]
        self.assertAlmostEqual(x, 0.0, places=6)
        self.assertAlmostEqual(z, 0.0, places=6)
        self.assertGreater(y, 0.5)

    def test_double_click_ground_requests_entity(self) -> None:
        added = []
        self.view.entity_added.connect(lambda x, z: added.append((x, z)))
        # Pick a point on the ground that is clearly empty: the screen position of world (-6, 0, -6).
        sx, sy = self.screen_of((-6.0, 0.0, -6.0))
        self.view.mouseDoubleClickEvent(mouse(QMouseEvent.Type.MouseButtonDblClick, (sx, sy)))
        self.assertEqual(len(added), 1)
        self.assertAlmostEqual(added[0][0], -6.0, places=4)
        self.assertAlmostEqual(added[0][1], -6.0, places=4)

    def test_malformed_entities_are_ignored(self) -> None:
        self.assertEqual(self.view.set_entities([None, "x", {"handle": "9", "transform": {"position": ["bad"]}}]), 1)


if __name__ == "__main__":
    unittest.main()
