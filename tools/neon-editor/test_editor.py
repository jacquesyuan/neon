from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parent))

from PySide6.QtCore import QEventLoop, QTimer
from PySide6.QtWidgets import QApplication

from editor import EditorWindow, find_cli


class EditorIntegrationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self) -> None:
        self.temp_dir = tempfile.TemporaryDirectory(prefix="neon-editor-test-")
        self.project_dir = Path(self.temp_dir.name)
        self.cli = find_cli(os.environ.get("NEON_TEST_CLI"), self.project_dir)
        self.window = EditorWindow(self.cli, self.project_dir)

    def tearDown(self) -> None:
        self.window.runner.stop()
        self.window.close()
        self.app.processEvents()
        self.temp_dir.cleanup()

    def wait_for_command(self, args: list[str]) -> int:
        loop = QEventLoop()
        timeout = QTimer()
        timeout.setSingleShot(True)
        timeout.timeout.connect(loop.quit)
        timeout.start(15000)
        result: list[int] = []

        def finished(code: int) -> None:
            result.append(code)
            loop.quit()

        self.window.runner.command_finished.connect(finished)
        try:
            self.assertTrue(self.window.run_command(args), "command did not start")
            if not result:
                loop.exec()
            self.assertTrue(result, "command timed out")
            return result[0]
        finally:
            self.window.runner.command_finished.disconnect(finished)
            timeout.stop()

    def test_cli_version_reaches_editor_output(self) -> None:
        self.assertEqual(self.wait_for_command(["--version"]), 0)
        self.assertIn("NEON Engine", self.window.output.toPlainText())
        self.assertEqual(self.window.windowTitle(), "NEON Editor - CPU Workspace")
        self.assertIn("unavailable", self.window.gpu_status.text().lower())

    def test_scene_create_validate_and_inspect(self) -> None:
        scene_path = self.project_dir / "EditorTest.scene.json"
        self.assertEqual(
            self.wait_for_command(["scene", "create", "EditorTest", str(scene_path), "--json"]), 0
        )
        self.window.load_scene(scene_path)
        self.assertEqual(self.window.scene_name.text(), "EditorTest")
        self.assertEqual(self.window.entity_count.text(), "1")
        self.assertEqual(self.window.entity_tree.topLevelItemCount(), 1)
        self.assertEqual(self.wait_for_command(["scene", "validate", str(scene_path), "--json"]), 0)


if __name__ == "__main__":
    unittest.main()
