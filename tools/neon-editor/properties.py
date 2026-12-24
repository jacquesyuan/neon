from __future__ import annotations

"""Properties panel for editing a selected scene entity in the NEON editor.

The panel is a thin view over a single entity dict. It never touches the
scene document directly -- when the user applies changes it emits
``entity_changed`` with a new, fully-formed entity dict, and the owning window
is responsible for merging it back into the scene and persisting the file.
"""

import copy
from typing import Any

from PySide6.QtCore import Signal
from PySide6.QtWidgets import (
    QDoubleSpinBox,
    QFormLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QPushButton,
    QVBoxLayout,
    QWidget,
)


def _vec(values: Any, n: int, default: float = 0.0) -> list[float]:
    out: list[float] = []
    try:
        items = list(values)
    except TypeError:
        items = []
    for i in range(n):
        try:
            out.append(float(items[i]) if i < len(items) else default)
        except (TypeError, ValueError):
            out.append(default)
    return out


class PropertiesPanel(QGroupBox):
    """Edit name / position / rotation (quaternion) / scale of one entity."""

    entity_changed = Signal(str, dict)  # handle, new entity dict
    entity_deleted = Signal(str)  # handle

    def __init__(self, parent: QWidget | None = None):
        super().__init__("Properties", parent)
        self._handle: str | None = None
        self._entity: dict | None = None

        layout = QVBoxLayout(self)
        self._placeholder = QLabel("Select an entity in the viewport or tree to edit it.")
        self._placeholder.setWordWrap(True)
        layout.addWidget(self._placeholder)

        self._form = QWidget(self)
        self._form.setVisible(False)
        form = QFormLayout(self._form)

        self.name_edit = QLineEdit(self._form)
        form.addRow("Name", self.name_edit)

        self.pos_x, self.pos_y, self.pos_z = self._spin_row(form, "Position", -1e6, 1e6)
        self.rot_x, self.rot_y, self.rot_z, self.rot_w = self._spin_row(form, "Rotation (x,y,z,w)", -1e6, 1e6, count=4)
        self.scl_x, self.scl_y, self.scl_z = self._spin_row(form, "Scale", 0.0, 1e6)

        layout.addWidget(self._form)

        buttons = QHBoxLayout()
        self.apply_btn = QPushButton("Apply", self)
        self.apply_btn.clicked.connect(self._apply)
        self.delete_btn = QPushButton("Delete", self)
        self.delete_btn.clicked.connect(self._delete)
        buttons.addWidget(self.apply_btn)
        buttons.addWidget(self.delete_btn)
        layout.addLayout(buttons)

    @staticmethod
    def _spin_row(form: QFormLayout, label: str, lo: float, hi: float, count: int = 3):
        spins = []
        row = QWidget()
        hbox = QHBoxLayout(row)
        hbox.setContentsMargins(0, 0, 0, 0)
        names = ["X", "Y", "Z", "W"]
        for i in range(count):
            spin = QDoubleSpinBox(row)
            spin.setRange(lo, hi)
            spin.setDecimals(3)
            spin.setSingleStep(0.1)
            spin.setFixedWidth(78)
            spin.setToolTip(f"{label} {names[i]}")
            hbox.addWidget(spin)
            spins.append(spin)
        form.addRow(label, row)
        return tuple(spins)

    # -------------------------------------------------------------- display
    def set_entity(self, handle: str, entity: dict) -> None:
        self._handle = handle
        self._entity = copy.deepcopy(entity)
        name = entity.get("name", "")
        transform = entity.get("transform") or {}
        pos = _vec(transform.get("position", [0.0, 0.0, 0.0]), 3)
        rot = _vec(transform.get("rotation", [0.0, 0.0, 0.0, 1.0]), 4)
        scl = _vec(transform.get("scale", [1.0, 1.0, 1.0]), 3)
        self.name_edit.setText(str(name))
        self.pos_x.setValue(pos[0]); self.pos_y.setValue(pos[1]); self.pos_z.setValue(pos[2])
        self.rot_x.setValue(rot[0]); self.rot_y.setValue(rot[1]); self.rot_z.setValue(rot[2]); self.rot_w.setValue(rot[3])
        self.scl_x.setValue(scl[0]); self.scl_y.setValue(scl[1]); self.scl_z.setValue(scl[2])
        self._placeholder.setVisible(False)
        self._form.setVisible(True)
        self.delete_btn.setEnabled(True)

    def clear(self) -> None:
        self._handle = None
        self._entity = None
        self._placeholder.setVisible(True)
        self._form.setVisible(False)

    # -------------------------------------------------------------- actions
    def _apply(self) -> None:
        if self._handle is None:
            return
        entity = {
            "handle": self._handle,
            "name": self.name_edit.text().strip() or "unnamed",
            "transform": {
                "position": [self.pos_x.value(), self.pos_y.value(), self.pos_z.value()],
                "rotation": [self.rot_x.value(), self.rot_y.value(), self.rot_z.value(), self.rot_w.value()],
                "scale": [self.scl_x.value(), self.scl_y.value(), self.scl_z.value()],
            },
        }
        self.entity_changed.emit(self._handle, entity)

    def _delete(self) -> None:
        if self._handle is not None:
            self.entity_deleted.emit(self._handle)
