from __future__ import annotations

import json
import os
from pathlib import Path
from typing import Callable, Iterable

from PySide6.QtCore import QObject, QProcess, Qt, Signal
from PySide6.QtGui import QAction, QTextCursor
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
    QPlainTextEdit,
    QPushButton,
    QSplitter,
    QStatusBar,
    QToolBar,
    QTreeWidget,
    QTreeWidgetItem,
    QVBoxLayout,
    QWidget,
)


CommandCallback = Callable[[int], None]


def find_cli(explicit: str | None = None, project_dir: Path | None = None) -> str:
    """Locate a real neon executable without invoking a shell."""
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit).expanduser())
    elif os.environ.get("NEON_CLI"):
        candidates.append(Path(os.environ["NEON_CLI"]).expanduser())
    else:
        roots = [Path.cwd()]
        if project_dir is not None and project_dir not in roots:
            roots.append(project_dir)
        names = ["neon.exe", "neon"] if os.name == "nt" else ["neon"]
        for root in roots:
            for preset in ("release", "dev", "debug", "relwithdebinfo"):
                for name in names:
                    candidates.extend(
                        [root / "build" / preset / name, root / "build" / preset / "Release" / name]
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
        self._command_actions: list[QAction] = []
        self._build_ui()
        self.refresh_content()
        self._set_busy(False, "Ready")

    def _build_ui(self) -> None:
        self.setWindowTitle("NEON Editor - CPU Workspace")
        self.resize(1280, 820)
        self.setStyleSheet(
            "QMainWindow, QGroupBox, QWidget { background: #202124; color: #e8eaed; }"
            "QGroupBox { border: 1px solid #5f6368; margin-top: 12px; padding-top: 8px; }"
            "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
            "QLineEdit, QPlainTextEdit, QTreeWidget, QListWidget { background: #17181a; color: #e8eaed; }"
            "QToolBar { background: #292a2d; border: 0; }"
            "QPushButton { background: #3c4043; padding: 5px; }"
            "QPushButton:hover { background: #5f6368; }"
        )
        toolbar = QToolBar("Editor commands", self)
        toolbar.setMovable(False)
        self.addToolBar(toolbar)
        self._add_action(toolbar, "New Scene", self.new_scene)
        self._add_action(toolbar, "Open Scene", self.open_scene)
        self._add_action(toolbar, "Save Scene Copy", self.save_scene_copy)
        self._add_action(toolbar, "Validate Scene", self.validate_scene)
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
        splitter.addWidget(self._make_scene_inspector())
        splitter.addWidget(self._make_engine_status())
        splitter.setSizes([250, 650, 280])

        self.output = QPlainTextEdit(self)
        self.output.setReadOnly(True)
        self.output.setMaximumBlockCount(5000)
        self.output.setPlaceholderText("CLI output and editor messages")
        dock = QGroupBox("Output Log", self)
        dock_layout = QVBoxLayout(dock)
        dock_layout.addWidget(self.output)
        # Keep the log visible below the three main panels.
        central = QWidget(self)
        central_layout = QVBoxLayout(central)
        central_layout.addWidget(splitter, 1)
        central_layout.addWidget(dock)
        self.setCentralWidget(central)

        self.status = QStatusBar(self)
        self.setStatusBar(self.status)
        self.status.showMessage("Ready")

    def _add_action(self, toolbar: QToolBar, text: str, callback) -> None:
        action = QAction(text, self)
        action.triggered.connect(lambda _checked=False, callback=callback: callback())
        toolbar.addAction(action)
        self._command_actions.append(action)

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
        self.rendering_status = QLabel("CPU scene inspector - GPU rendering is unavailable", group)
        self.rendering_status.setWordWrap(True)
        layout.addWidget(self.rendering_status)
        self.entity_tree = QTreeWidget(group)
        self.entity_tree.setHeaderLabels(["Entity", "Handle", "Position"])
        layout.addWidget(self.entity_tree, 1)
        self.scene_preview = QPlainTextEdit(group)
        self.scene_preview.setReadOnly(True)
        self.scene_preview.setMaximumHeight(150)
        layout.addWidget(self.scene_preview)
        return group

    def _make_engine_status(self) -> QWidget:
        group = QGroupBox("Engine Status")
        layout = QFormLayout(group)
        self.cli_status = QLabel(self.cli_path, group)
        self.cli_status.setWordWrap(True)
        self.version_status = QLabel("Not checked", group)
        self.gpu_status = QLabel("Unavailable: no rendering backend", group)
        self.gpu_status.setWordWrap(True)
        self.project_status = QLabel(str(self.project_dir), group)
        self.project_status.setWordWrap(True)
        layout.addRow("CLI", self.cli_status)
        layout.addRow("Version", self.version_status)
        layout.addRow("GPU", self.gpu_status)
        layout.addRow("Project", self.project_status)
        return group

    def append_output(self, text: str) -> None:
        self.output.moveCursor(QTextCursor.MoveOperation.End)
        self.output.insertPlainText(text)
        self.output.moveCursor(QTextCursor.MoveOperation.End)

    def _set_busy(self, busy: bool, message: str) -> None:
        for action in self._command_actions:
            action.setEnabled(not busy)
        self.stop_action.setEnabled(busy)
        self.status.showMessage(message)

    def _project_path(self, path: Path) -> Path:
        path = path.expanduser()
        return path if path.is_absolute() else self.project_dir / path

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
        if exit_code == 0:
            self.version_status.setText("CLI executable responded")
        else:
            self.version_status.setText("CLI check failed")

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

    def new_scene(self) -> None:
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
        self._scene_data = data
        self._scene_path = path.resolve()
        self.scene_name.setText(str(data.get("name", "")))
        self.scene_path.setText(str(self._scene_path))
        entities = data.get("entities", [])
        self.entity_count.setText(str(len(entities) if isinstance(entities, list) else 0))
        self.entity_tree.clear()
        if isinstance(entities, list):
            for entity in entities:
                if not isinstance(entity, dict):
                    continue
                transform = entity.get("transform", {})
                position = transform.get("position", []) if isinstance(transform, dict) else []
                item = QTreeWidgetItem(
                    [str(entity.get("name", "<unnamed>")), str(entity.get("handle", "")), str(position)]
                )
                self.entity_tree.addTopLevelItem(item)
        self.scene_preview.setPlainText(json.dumps(data, indent=2))
        self.append_output(f"Loaded scene: {self._scene_path}\n")

    def validate_scene(self) -> None:
        if self._scene_path is None:
            self.append_output("Open a scene before validating it.\n")
            return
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

    def closeEvent(self, event) -> None:
        self.runner.stop()
        event.accept()
