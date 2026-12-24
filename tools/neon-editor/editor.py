from __future__ import annotations

import copy
import json
import os
import sys
import uuid
from pathlib import Path
from typing import Callable, Iterable

from PySide6.QtCore import QFileSystemWatcher, QObject, QProcess, Qt, Signal
from PySide6.QtGui import QAction, QKeySequence, QTextCursor
from PySide6.QtWidgets import (
    QFileDialog,
    QFormLayout,
    QGroupBox,
    QHBoxLayout,
    QInputDialog,
    QLabel,
    QLineEdit,
    QListWidget,
    QListWidgetItem,
    QMainWindow,
    QMessageBox,
    QPlainTextEdit,
    QPushButton,
    QSplitter,
    QStatusBar,
    QTabWidget,
    QToolBar,
    QTreeWidget,
    QTreeWidgetItem,
    QVBoxLayout,
    QWidget,
)

from properties import PropertiesPanel
from viewport import SceneViewport
from viewport3d import Scene3DView


CommandCallback = Callable[[int], None]
MAX_UNDO = 200


def _cli_names() -> list[str]:
    return ["neon.exe", "neon"] if os.name == "nt" else ["neon"]


def find_cli(explicit: str | None = None, project_dir: Path | None = None) -> str:
    """Locate a real neon executable without invoking a shell.

    Search order: --cli, $NEON_CLI, the directory of this executable (bundled
    release), then build/<preset>/ under the current directory and project.
    """
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit).expanduser())
    elif os.environ.get("NEON_CLI"):
        candidates.append(Path(os.environ["NEON_CLI"]).expanduser())
    else:
        names = _cli_names()
        if getattr(sys, "frozen", False):
            for name in names:
                candidates.append(Path(sys.executable).resolve().parent / name)
        roots = [Path.cwd()]
        if project_dir is not None and project_dir not in roots:
            roots.append(project_dir)
        for root in roots:
            for preset in ("release", "dev", "debug", "relwithdebinfo"):
                for name in names:
                    candidates.extend(
                        [root / "build" / preset / name, root / "build" / preset / "Release" / name]
                        + [root / "build" / preset / cfg / name for cfg in ("RelWithDebInfo", "Debug")]
                    )
    for candidate in candidates:
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return str(candidate.resolve())
    searched = ", ".join(str(candidate) for candidate in candidates)
    raise FileNotFoundError(f"could not find the neon CLI; tried: {searched or '<no candidates>'}")


class CliProcess(QObject):
    output_received = Signal(str)
    command_finished = Signal(int)

    def __init__(self, cli_path: str, project_dir: Path, parent=None):
        super().__init__(parent)
        self.process = QProcess(self)
        self.process.setProgram(cli_path)
        self.process.setWorkingDirectory(str(project_dir))
        self.process.setProcessChannelMode(QProcess.ProcessChannelMode.SeparateChannels)
        self.process.readyReadStandardOutput.connect(self._read_stdout)
        self.process.readyReadStandardError.connect(self._read_stderr)
        self.process.finished.connect(self._finished)
        self.process.errorOccurred.connect(self._error)
        self._finished_guard = False

    @property
    def is_running(self) -> bool:
        return self.process.state() != QProcess.ProcessState.NotRunning

    def start(self, args: Iterable[str]) -> bool:
        if self.is_running:
            return False
        self._finished_guard = False
        self.process.setArguments([str(arg) for arg in args])
        self.process.start()
        return True

    def stop(self) -> None:
        if self.is_running:
            self.process.kill()
            self.process.waitForFinished(1000)

    def _read_stdout(self) -> None:
        text = bytes(self.process.readAllStandardOutput()).decode("utf-8", errors="replace")
        if text:
            self.output_received.emit(text)

    def _read_stderr(self) -> None:
        text = bytes(self.process.readAllStandardError()).decode("utf-8", errors="replace")
        if text:
            self.output_received.emit(text)

    def _finished(self, exit_code: int, _exit_status) -> None:
        self._read_stdout()
        self._read_stderr()
        if self._finished_guard:
            return
        self._finished_guard = True
        self.command_finished.emit(int(exit_code))

    def _error(self, error) -> None:
        self._read_stderr()
        if error == QProcess.ProcessError.FailedToStart:
            self.output_received.emit("could not start the neon CLI\n")
            if not self._finished_guard:
                self._finished_guard = True
                self.command_finished.emit(2)


class EditorWindow(QMainWindow):
    def __init__(self, cli_path: str, project_dir: Path | None = None, parent=None):
        super().__init__(parent)
        self.cli_path = cli_path
        self.project_dir = (project_dir or Path.cwd()).resolve()
        self.runner = CliProcess(cli_path, self.project_dir, self)
        self.runner.output_received.connect(self.append_output)
        self.runner.command_finished.connect(self._command_finished)
        self._callback: CommandCallback | None = None
        self._scene_data: dict = {}
        self._scene_path: Path | None = None
        self._dirty = False
        self._undo: list[dict] = []
        self._redo: list[dict] = []
        self._command_actions: list[QAction] = []
        self._scene_only_actions: list[QAction] = []
        self._watcher = QFileSystemWatcher(self)
        self._watcher.fileChanged.connect(self._on_file_changed)
        self._build_ui()
        self.refresh_content()
        self._set_busy(False, "Ready")
        self._update_title()

    # ------------------------------------------------------------------ UI
    def _build_ui(self) -> None:
        self.setWindowTitle("NEON Editor")
        self.resize(1480, 900)
        self.setStyleSheet(
            "QMainWindow, QGroupBox, QWidget { background: #1d1f24; color: #e8eaed; }"
            "QGroupBox { border: 1px solid #3c4043; margin-top: 12px; padding-top: 8px; }"
            "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; color: #9aa0a6; }"
            "QLineEdit, QPlainTextEdit, QTreeWidget, QListWidget { background: #14161a; color: #e8eaed;"
            " border: 1px solid #3c4043; }"
            "QToolBar { background: #262930; border: 0; spacing: 4px; padding: 3px; }"
            "QToolButton { color: #e8eaed; padding: 5px 9px; border-radius: 4px; }"
            "QToolButton:hover { background: #3c4043; }"
            "QPushButton { background: #3c4043; padding: 5px 10px; border-radius: 4px; }"
            "QPushButton:hover { background: #5f6368; }"
            "QPushButton:disabled, QToolButton:disabled { color: #6b6f76; }"
            "QTabWidget::pane { border: 1px solid #3c4043; }"
            "QTabBar::tab { background: #262930; padding: 6px 14px; }"
            "QTabBar::tab:selected { background: #3b4a63; }"
            "QStatusBar { background: #262930; }"
        )
        toolbar = QToolBar("Editor commands", self)
        toolbar.setMovable(False)
        self.addToolBar(toolbar)
        self._add_action(toolbar, "New", self.new_scene)
        self._add_action(toolbar, "Open", self.open_scene)
        self._scene_only_action(toolbar, "Save", self.save_scene, QKeySequence.StandardKey.Save)
        self._scene_only_action(toolbar, "Save As", self.save_scene_copy)
        self._scene_only_action(toolbar, "Validate", self.validate_scene)
        toolbar.addSeparator()
        self._scene_only_action(toolbar, "Undo", self.undo, QKeySequence.StandardKey.Undo)
        self._scene_only_action(toolbar, "Redo", self.redo, QKeySequence.StandardKey.Redo)
        self.add_entity_action = self._scene_only_action(toolbar, "Add Entity", self.add_entity_at_origin, "Ctrl+E")
        self._scene_only_action(toolbar, "Delete", self.delete_selected, QKeySequence.StandardKey.Delete)
        # F / Home are handled by the 3D view itself, so they never steal keys from text fields.
        self._add_action(toolbar, "Focus", self.focus_selected)
        self._add_action(toolbar, "Frame All", self.frame_all)
        toolbar.addSeparator()
        self._add_action(toolbar, "CPU Profile", lambda: self.run_command(["profile", "--cpu", "--json"]))
        self._add_action(toolbar, "Audio Test", self.audio_test)
        self._add_action(toolbar, "AI Check", lambda: self.run_command(["ai", "test", "--json"]))
        self._add_action(toolbar, "Run Tests", lambda: self.run_command(["test", "--all"]))
        toolbar.addSeparator()
        self.stop_action = QAction("Stop", self)
        self.stop_action.triggered.connect(lambda _checked=False: self.runner.stop())
        toolbar.addAction(self.stop_action)

        splitter = QSplitter(Qt.Orientation.Horizontal, self)
        splitter.addWidget(self._make_content_browser())

        center = QSplitter(Qt.Orientation.Vertical, self)
        center.addWidget(self._make_viewport())
        center.addWidget(self._make_output())
        center.setSizes([620, 200])
        splitter.addWidget(center)

        right = QSplitter(Qt.Orientation.Vertical, self)
        right.addWidget(self._make_scene_inspector())
        right.addWidget(self._make_properties())
        right.addWidget(self._make_engine_status())
        right.setSizes([300, 320, 160])
        splitter.addWidget(right)

        splitter.setSizes([240, 800, 360])
        self.setCentralWidget(splitter)

        self.status = QStatusBar(self)
        self.setStatusBar(self.status)
        self.status.showMessage("Ready")

    def _add_action(self, toolbar: QToolBar, text: str, callback, shortcut=None) -> QAction:
        action = QAction(text, self)
        action.triggered.connect(lambda _checked=False, callback=callback: callback())
        if shortcut is not None:
            action.setShortcut(QKeySequence(shortcut))
            action.setShortcutContext(Qt.ShortcutContext.WindowShortcut)
        toolbar.addAction(action)
        self.addAction(action)  # shortcuts work even when the toolbar is hidden
        self._command_actions.append(action)
        return action

    def _scene_only_action(self, toolbar: QToolBar, text: str, callback, shortcut=None) -> QAction:
        """Add a toolbar action that stays disabled until a scene has been created/opened."""
        action = self._add_action(toolbar, text, callback, shortcut)
        self._scene_only_actions.append(action)
        action.setEnabled(False)
        return action

    def _make_content_browser(self) -> QWidget:
        group = QGroupBox("Content Browser")
        layout = QVBoxLayout(group)
        self.content_list = QListWidget(group)
        self.content_list.itemDoubleClicked.connect(self._content_activated)
        layout.addWidget(self.content_list)
        buttons = QHBoxLayout()
        refresh = QPushButton("Refresh", group)
        refresh.clicked.connect(lambda _checked=False: self.refresh_content())
        choose = QPushButton("Choose Folder", group)
        choose.clicked.connect(lambda _checked=False: self.choose_project_folder())
        buttons.addWidget(refresh)
        buttons.addWidget(choose)
        layout.addLayout(buttons)
        return group

    def _make_viewport(self) -> QWidget:
        group = QGroupBox("Viewport")
        layout = QVBoxLayout(group)
        self.tabs = QTabWidget(group)
        self.view3d = Scene3DView(self.tabs)
        self.view3d.entity_selected.connect(self._on_entity_selected)
        self.view3d.entity_moved.connect(self._on_entity_moved)
        self.view3d.entity_added.connect(self._on_entity_added)
        self.tabs.addTab(self.view3d, "3D")
        self.viewport = SceneViewport(self.tabs)
        self.viewport.entity_selected.connect(self._on_entity_selected)
        self.viewport.entity_added.connect(self._on_entity_added)
        self.tabs.addTab(self.viewport, "Top 2D")
        layout.addWidget(self.tabs)
        hint = QLabel(
            "3D: drag empty = orbit · right-drag = pan · wheel = zoom · drag entity = move on ground · "
            "Shift+drag = height · double-click ground = add · F = focus · Home = frame all",
            group,
        )
        hint.setWordWrap(True)
        layout.addWidget(hint)
        return group

    def _make_output(self) -> QWidget:
        group = QGroupBox("Output Log")
        layout = QVBoxLayout(group)
        self.output = QPlainTextEdit(group)
        self.output.setReadOnly(True)
        self.output.setMaximumBlockCount(5000)
        self.output.setPlaceholderText("CLI output and editor messages")
        layout.addWidget(self.output)
        return group

    def _make_scene_inspector(self) -> QWidget:
        group = QGroupBox("Scene Inspector")
        layout = QVBoxLayout(group)
        form = QFormLayout()
        self.scene_name = QLineEdit(group)
        self.scene_name.setReadOnly(True)
        self.scene_path = QLineEdit(group)
        self.scene_path.setReadOnly(True)
        self.entity_count = QLabel("0", group)
        form.addRow("Scene", self.scene_name)
        form.addRow("Path", self.scene_path)
        form.addRow("Entities", self.entity_count)
        layout.addLayout(form)
        self.entity_tree = QTreeWidget(group)
        self.entity_tree.setHeaderLabels(["Entity", "Handle", "Position"])
        self.entity_tree.itemClicked.connect(self._on_tree_clicked)
        layout.addWidget(self.entity_tree, 1)
        return group

    def _make_properties(self) -> QWidget:
        panel = PropertiesPanel(self)
        panel.entity_changed.connect(self._on_entity_changed)
        panel.entity_deleted.connect(self._on_entity_deleted)
        self.properties = panel
        return panel

    def _make_engine_status(self) -> QWidget:
        group = QGroupBox("Engine Status")
        layout = QFormLayout(group)
        self.cli_status = QLabel(self.cli_path, group)
        self.cli_status.setWordWrap(True)
        self.version_status = QLabel("Not checked", group)
        self.gpu_status = QLabel("Unavailable: CPU software renderer only", group)
        self.gpu_status.setWordWrap(True)
        self.project_status = QLabel(str(self.project_dir), group)
        self.project_status.setWordWrap(True)
        layout.addRow("CLI", self.cli_status)
        layout.addRow("Version", self.version_status)
        layout.addRow("GPU", self.gpu_status)
        layout.addRow("Project", self.project_status)
        return group

    # -------------------------------------------------------------- output
    def append_output(self, text: str) -> None:
        self.output.moveCursor(QTextCursor.MoveOperation.End)
        self.output.insertPlainText(text)
        self.output.moveCursor(QTextCursor.MoveOperation.End)

    def _set_busy(self, busy: bool, message: str) -> None:
        for action in self._command_actions:
            action.setEnabled(not busy)
        for action in self._scene_only_actions:
            action.setEnabled(not busy and self._scene_path is not None and bool(self._scene_data))
        self.stop_action.setEnabled(busy)
        self.status.showMessage(message)

    def _update_title(self) -> None:
        name = self._scene_path.name if self._scene_path else "no scene"
        mark = " *" if self._dirty else ""
        self.setWindowTitle(f"NEON Editor - {name}{mark}")

    def _set_dirty(self, dirty: bool) -> None:
        self._dirty = dirty
        self._update_title()

    def _project_path(self, path: Path) -> Path:
        path = path.expanduser()
        return path if path.is_absolute() else self.project_dir / path

    # ------------------------------------------------------------ commands
    def run_command(self, args: Iterable[str], callback: CommandCallback | None = None) -> bool:
        args = [str(arg) for arg in args]
        if self.runner.is_running:
            self.append_output("A command is already running; stop it before starting another.\n")
            return False
        self.runner.process.setWorkingDirectory(str(self.project_dir))
        self._callback = callback
        self._set_busy(True, "Running: neon " + " ".join(args))
        if not self.runner.start(args):
            self._callback = None
            self._set_busy(False, "Could not start command")
            return False
        return True

    def _command_finished(self, exit_code: int) -> None:
        self._set_busy(False, f"Command finished with exit code {exit_code}")
        self.append_output(f"\n[neon exit code: {exit_code}]\n")
        callback, self._callback = self._callback, None
        if callback is not None:
            callback(exit_code)

    def refresh_engine_status(self) -> None:
        self.run_command(["--version"], self._version_finished)

    def _version_finished(self, exit_code: int) -> None:
        self.version_status.setText("CLI executable responded" if exit_code == 0 else "CLI check failed")

    # -------------------------------------------------------------- content
    def refresh_content(self) -> None:
        self.content_list.clear()
        try:
            entries = sorted(self.project_dir.iterdir(), key=lambda path: (not path.is_dir(), path.name.lower()))
        except OSError as error:
            self.append_output(f"Could not browse {self.project_dir}: {error}\n")
            return
        for path in entries:
            if path.name.startswith(".") or path.name in {"build", "dist", "out", "__pycache__"}:
                continue
            item = QListWidgetItem(("[DIR] " if path.is_dir() else "") + path.name)
            item.setData(Qt.ItemDataRole.UserRole, str(path))
            self.content_list.addItem(item)
        self.project_status.setText(str(self.project_dir))

    def choose_project_folder(self) -> None:
        selected = QFileDialog.getExistingDirectory(self, "Choose project folder", str(self.project_dir))
        if selected:
            self.project_dir = Path(selected).resolve()
            self.refresh_content()

    def _content_activated(self, item: QListWidgetItem) -> None:
        path = Path(item.data(Qt.ItemDataRole.UserRole))
        if path.is_dir():
            self.project_dir = path.resolve()
            self.refresh_content()
        elif path.suffix.lower() == ".json":
            self.open_scene_path(path)
        else:
            self.append_output(f"Selected file: {path} ({path.stat().st_size} bytes)\n")

    # --------------------------------------------------------------- scenes
    def new_scene(self) -> None:
        if not self._confirm_discard():
            return
        name, accepted = QInputDialog.getText(self, "New Scene", "Scene name:", text="Untitled")
        if not accepted or not name.strip():
            return
        path, accepted = QFileDialog.getSaveFileName(
            self, "Create Scene", str(self.project_dir / f"{name.strip()}.scene.json"), "NEON scenes (*.scene.json *.json)"
        )
        if not accepted or not path:
            return
        destination = self._project_path(Path(path))
        if destination.suffix == "":
            destination = destination.with_suffix(".scene.json")
        self.run_command(
            ["scene", "create", name.strip(), str(destination), "--json"],
            lambda status: self.load_scene(destination) if status == 0 else None,
        )

    def open_scene(self) -> None:
        if not self._confirm_discard():
            return
        path, _ = QFileDialog.getOpenFileName(
            self, "Open Scene", str(self.project_dir), "NEON scenes (*.scene.json *.json)"
        )
        if path:
            self.open_scene_path(Path(path))

    def open_scene_path(self, path: Path) -> None:
        path = self._project_path(path)
        self.run_command(
            ["scene", "validate", str(path), "--json"],
            lambda status: self.load_scene(path) if status == 0 else None,
        )

    def load_scene(self, path: Path) -> None:
        path = self._project_path(path)
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError) as error:
            self.append_output(f"Could not load scene {path}: {error}\n")
            return
        if not isinstance(data, dict) or data.get("format") != "neon.scene":
            self.append_output(f"Could not load scene {path}: invalid NEON scene root\n")
            return
        self._watch(None)
        self._scene_data = data
        self._scene_path = path.resolve()
        self._undo.clear()
        self._redo.clear()
        self._set_dirty(False)
        self._watch(self._scene_path)
        self._refresh_scene_views()
        self._set_busy(False, f"Loaded scene: {self._scene_path.name}")
        self.append_output(f"Loaded scene: {self._scene_path}\n")

    def _watch(self, path: Path | None) -> None:
        for existing in self._watcher.files():
            self._watcher.removePath(existing)
        if path is not None and path.exists():
            self._watcher.addPath(str(path))

    def _refresh_scene_views(self) -> None:
        data = self._scene_data
        self.scene_name.setText(str(data.get("name", "")))
        self.scene_path.setText(str(self._scene_path) if self._scene_path else "")
        entities = data.get("entities", [])
        if not isinstance(entities, list):
            entities = []
        self.entity_count.setText(str(len(entities)))
        selected = self.view3d.selected_handle
        self.entity_tree.clear()
        for entity in entities:
            if not isinstance(entity, dict):
                continue
            transform = entity.get("transform", {})
            position = transform.get("position", []) if isinstance(transform, dict) else []
            item = QTreeWidgetItem(
                [str(entity.get("name", "<unnamed>")), str(entity.get("handle", "")), str(position)]
            )
            self.entity_tree.addTopLevelItem(item)
        self.view3d.set_entities(entities)
        self.viewport.set_entities(entities)
        if selected and self._find_entity(selected) is not None:
            self._select_entity(selected)
        else:
            self._select_entity(None)

    def validate_scene(self) -> None:
        if self._scene_path is None:
            self.append_output("Open a scene before validating it.\n")
            return
        self.run_command(["scene", "validate", str(self._scene_path), "--json"])

    def _write_atomic(self, path: Path) -> None:
        tmp = path.with_name(f".{path.name}.tmp-{os.getpid()}")
        tmp.write_text(json.dumps(self._scene_data, indent=2) + "\n", encoding="utf-8")
        os.replace(tmp, path)

    def save_scene(self) -> None:
        if not self._scene_data or self._scene_path is None:
            self.append_output("Open a scene before saving.\n")
            return
        try:
            self._watch(None)
            self._write_atomic(self._scene_path)
        except OSError as error:
            self.append_output(f"Could not save scene: {error}\n")
            self._watch(self._scene_path)
            return
        self._watch(self._scene_path)
        self._set_dirty(False)
        self.append_output(f"Saved scene: {self._scene_path}\n")
        self.run_command(["scene", "validate", str(self._scene_path), "--json"])

    def save_scene_copy(self) -> None:
        if not self._scene_data:
            self.append_output("Open a scene before saving a copy.\n")
            return
        path, _ = QFileDialog.getSaveFileName(
            self, "Save Scene Copy", str(self.project_dir / "scene-copy.scene.json"), "NEON scenes (*.scene.json *.json)"
        )
        if not path:
            return
        destination = self._project_path(Path(path))
        try:
            destination.write_text(json.dumps(self._scene_data, indent=2) + "\n", encoding="utf-8")
        except OSError as error:
            self.append_output(f"Could not save scene copy: {error}\n")
            return
        self.run_command(["scene", "validate", str(destination), "--json"])

    def audio_test(self) -> None:
        destination = self.project_dir / "neon-editor-audio.wav"
        self.run_command(["audio", "test", "--output", str(destination), "--seconds", "0.1", "--json"])

    def _confirm_discard(self) -> bool:
        if not self._dirty:
            return True
        answer = QMessageBox.question(
            self,
            "Unsaved changes",
            "The scene has unsaved changes. Discard them?",
            QMessageBox.StandardButton.Discard | QMessageBox.StandardButton.Cancel,
        )
        return answer == QMessageBox.StandardButton.Discard

    # ---------------------------------------------------- undo / redo / live
    def _checkpoint(self) -> None:
        self._undo.append(copy.deepcopy(self._scene_data))
        if len(self._undo) > MAX_UNDO:
            del self._undo[0]
        self._redo.clear()

    def undo(self) -> None:
        if not self._undo:
            self.status.showMessage("Nothing to undo", 2000)
            return
        self._redo.append(copy.deepcopy(self._scene_data))
        self._scene_data = self._undo.pop()
        self._set_dirty(True)
        self._refresh_scene_views()
        self.append_output("Undo\n")

    def redo(self) -> None:
        if not self._redo:
            self.status.showMessage("Nothing to redo", 2000)
            return
        self._undo.append(copy.deepcopy(self._scene_data))
        self._scene_data = self._redo.pop()
        self._set_dirty(True)
        self._refresh_scene_views()
        self.append_output("Redo\n")

    def _on_file_changed(self, _path: str) -> None:
        """Reload when an external tool (an AI agent via MCP, or git) edits the open scene."""
        if self._scene_path is None:
            return
        self._watch(self._scene_path)  # atomic replaces drop the watch; re-arm it
        try:
            data = json.loads(self._scene_path.read_text(encoding="utf-8"))
        except (OSError, ValueError) as error:
            self.append_output(f"External change could not be read yet: {error}\n")
            return
        if not isinstance(data, dict) or data == self._scene_data:
            return
        if self._dirty:
            self.append_output(
                "Scene changed on disk while you have unsaved edits. Keeping your version; "
                "Save to overwrite, or Open the file again to discard edits.\n"
            )
            return
        self._scene_data = data
        self._refresh_scene_views()
        self.append_output(f"Reloaded scene after an external change: {self._scene_path.name}\n")

    # --------------------------------------------------------- entity edits
    def _find_entity(self, handle: str) -> dict | None:
        for entity in self._scene_data.get("entities", []):
            if isinstance(entity, dict) and str(entity.get("handle", "")) == handle:
                return entity
        return None

    def _select_entity(self, handle: str | None) -> None:
        self.view3d.select(handle)
        self.viewport.select(handle)
        if handle is None:
            self.properties.clear()
            return
        entity = self._find_entity(handle)
        if entity is not None:
            self.properties.set_entity(handle, entity)

    def _on_entity_selected(self, handle: str) -> None:
        self._select_entity(handle)

    def _on_tree_clicked(self, item: QTreeWidgetItem, _column: int) -> None:
        handle = item.text(1)
        if handle:
            self._select_entity(handle)
            self.view3d.focus_selected()

    def _on_entity_moved(self, handle: str, x: float, y: float, z: float) -> None:
        entity = self._find_entity(handle)
        if entity is None:
            return
        self._checkpoint()
        transform = entity.setdefault("transform", {})
        transform["position"] = [round(x, 4), round(y, 4), round(z, 4)]
        self._set_dirty(True)
        self._refresh_scene_views()
        self.append_output(f"Moved {entity.get('name', handle)} to ({x:.2f}, {y:.2f}, {z:.2f})\n")

    def add_entity_at_origin(self) -> None:
        self._on_entity_added(0.0, 0.0)

    def _on_entity_added(self, world_x: float, world_z: float) -> None:
        if self._scene_path is None or not self._scene_data:
            self.append_output("Create a new scene or open a scene before adding entities.\n")
            return
        self._checkpoint()
        handle = str(uuid.uuid4().int % (2**32))
        entity = {
            "handle": handle,
            "name": f"entity_{len(self._scene_data.get('entities', [])) + 1}",
            "transform": {
                "position": [round(world_x, 3), 0.0, round(world_z, 3)],
                "rotation": [0.0, 0.0, 0.0, 1.0],
                "scale": [1.0, 1.0, 1.0],
            },
        }
        self._scene_data.setdefault("entities", []).append(entity)
        self._set_dirty(True)
        self._refresh_scene_views()
        self._select_entity(handle)
        self.append_output(f"Added entity {entity['name']} at ({world_x:.2f}, {world_z:.2f})\n")

    def _on_entity_changed(self, handle: str, new_entity: dict) -> None:
        entities = self._scene_data.get("entities", [])
        self._checkpoint()
        for i, entity in enumerate(entities):
            if isinstance(entity, dict) and str(entity.get("handle", "")) == handle:
                entities[i] = new_entity
                break
        self._set_dirty(True)
        self._refresh_scene_views()
        self._select_entity(handle)
        self.append_output(f"Updated entity {new_entity.get('name', handle)}\n")

    def delete_selected(self) -> None:
        handle = self.view3d.selected_handle
        if handle is None:
            self.append_output("Select an entity to delete it.\n")
            return
        self._on_entity_deleted(handle)

    def _on_entity_deleted(self, handle: str) -> None:
        if self._find_entity(handle) is None:
            return
        self._checkpoint()
        entities = self._scene_data.get("entities", [])
        self._scene_data["entities"] = [
            e for e in entities if not (isinstance(e, dict) and str(e.get("handle", "")) == handle)
        ]
        self._set_dirty(True)
        self._refresh_scene_views()
        self.append_output(f"Deleted entity {handle}\n")

    def focus_selected(self) -> None:
        self.view3d.focus_selected()

    def frame_all(self) -> None:
        self.view3d.frame_all()

    def closeEvent(self, event) -> None:
        if not self._confirm_discard():
            event.ignore()
            return
        self.runner.stop()
        event.accept()
