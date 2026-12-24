from __future__ import annotations

"""Interactive 3D scene viewport for the NEON editor (CPU software renderer).

Rendering happens entirely on the CPU with QPainter: every entity is a
transformed cube (scale -> rotate -> translate from the scene JSON), faces are
depth-sorted (painter's algorithm) and lit with a single directional light.
No OpenGL or GPU is used, so it runs anywhere Qt does.

Controls
  Left-drag empty space   orbit camera
  Right/Middle-drag       pan camera
  Mouse wheel             zoom
  Left-drag entity        move on the ground plane (XZ)
  Shift + left-drag       move vertically (Y)
  Double-click ground     add an entity there
  Double-click entity     focus camera on it
  F / Home                focus selection / frame whole scene
"""

import math

from PySide6.QtCore import QPointF, Qt, Signal
from PySide6.QtGui import QBrush, QColor, QFont, QLinearGradient, QPainter, QPen, QPolygonF
from PySide6.QtWidgets import QWidget

from scene3d import (
    CUBE_EDGES,
    NEAR_PLANE,
    OrbitCamera,
    Projector,
    add,
    build_box,
    clip_segment_near,
    mul,
    normalize,
    palette_color,
    point_in_polygon,
    scene_bounds,
    sub,
)

LIGHT_DIR = normalize((0.45, 1.0, 0.35))
GRID_HALF = 20
DRAG_NONE, DRAG_ORBIT, DRAG_PAN, DRAG_MOVE, DRAG_LIFT = range(5)


class Scene3DView(QWidget):
    """Orbitable 3D view of the entities in a NEON scene document."""

    entity_selected = Signal(str)
    entity_moved = Signal(str, float, float, float)  # handle, x, y, z (drag released)
    entity_added = Signal(float, float)  # ground x, z under a double-click

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setMinimumSize(320, 240)
        self.setMouseTracking(False)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.camera = OrbitCamera()
        self._entities: list[dict] = []
        self._selected: str | None = None
        self._overrides: dict[str, tuple[float, float, float]] = {}
        self._drag = DRAG_NONE
        self._last = (0.0, 0.0)
        self._drag_handle: str | None = None
        self._start_pos = (0.0, 0.0, 0.0)
        self._start_hit = (0.0, 0.0, 0.0)
        self._start_mouse_y = 0.0
        self._lift_scale = 0.01
        self._moved = False
        self._stats = ""

    # ------------------------------------------------------------ data API
    def set_entities(self, entities) -> int:
        """Replace the displayed scene. Malformed entries are skipped."""
        self._entities = [e for e in (entities or []) if isinstance(e, dict)]
        self._overrides.clear()
        valid = sum(1 for e in self._entities if build_box(e) is not None)
        if self._selected and not any(str(e.get("handle")) == self._selected for e in self._entities):
            self._selected = None
        self.update()
        return valid

    def select(self, handle: str | None) -> None:
        """Select an entity without emitting a signal."""
        self._selected = handle
        self.update()

    @property
    def selected_handle(self) -> str | None:
        return self._selected

    def focus_selected(self) -> None:
        for e in self._entities:
            if str(e.get("handle")) == self._selected:
                box = build_box(e)
                if box is not None:
                    self.camera.focus(box.position, max(1.0, max(abs(s) for s in box.scale)))
                    self.update()
                return

    def frame_all(self) -> None:
        boxes = [b for b in (build_box(e) for e in self._entities) if b is not None]
        centre, radius = scene_bounds(boxes)
        self.camera.target = centre
        self.camera.distance = max(4.0, radius * 3.0)
        self.update()

    def reset_camera(self) -> None:
        self.camera = OrbitCamera()
        self.update()

    def stats_text(self) -> str:
        return self._stats

    # ------------------------------------------------------------ geometry
    def _projector(self) -> Projector:
        return Projector.for_camera(self.camera, self.width(), self.height())

    def _current_boxes(self):
        boxes = []
        for e in self._entities:
            handle = str(e.get("handle", ""))
            if handle in self._overrides:
                e = dict(e)
                t = dict(e.get("transform") or {})
                t["position"] = list(self._overrides[handle])
                e["transform"] = t
            box = build_box(e)
            if box is not None:
                boxes.append(box)
        return boxes

    def _pick(self, pos: QPointF) -> str | None:
        proj = self._projector()
        best: tuple[float, str] | None = None
        for box in self._current_boxes():
            for idx, _normal in box.faces:
                poly = [proj.project(box.verts[i]) for i in idx]
                if any(p is None for p in poly):
                    continue
                pts = [(p[0], p[1]) for p in poly]
                if point_in_polygon(pos.x(), pos.y(), pts):
                    depth = min(p[2] for p in poly)
                    if best is None or depth < best[0]:
                        best = (depth, box.handle)
        return best[1] if best else None

    # -------------------------------------------------------------- paint
    def paintEvent(self, _event) -> None:  # noqa: N802 (Qt override)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
        w, h = self.width(), self.height()
        grad = QLinearGradient(0, 0, 0, h)
        grad.setColorAt(0.0, QColor("#1b1f2a"))
        grad.setColorAt(1.0, QColor("#0c0e13"))
        painter.fillRect(0, 0, w, h, QBrush(grad))

        proj = self._projector()
        self._draw_grid(painter, proj)
        boxes = self._current_boxes()
        self._draw_boxes(painter, proj, boxes)
        self._draw_gizmo(painter, proj, boxes)
        self._draw_overlay(painter, boxes)
        painter.end()

    def _draw_grid(self, painter: QPainter, proj: Projector) -> None:
        for i in range(-GRID_HALF, GRID_HALF + 1):
            major = i % 5 == 0
            color = QColor(70, 80, 98) if major else QColor(44, 50, 62)
            if i == 0:
                color = QColor(120, 130, 150)
            pen = QPen(color, 1.4 if i == 0 else (1.0 if major else 0.7))
            painter.setPen(pen)
            for a, b in (
                ((i, 0.0, -GRID_HALF), (i, 0.0, GRID_HALF)),
                ((-GRID_HALF, 0.0, i), (GRID_HALF, 0.0, i)),
            ):
                seg = clip_segment_near(a, b, proj)
                if seg:
                    painter.drawLine(QPointF(*seg[0]), QPointF(*seg[1]))
        # Axis direction hints at the grid ends.
        painter.setPen(QPen(QColor(230, 90, 90), 2))
        self._draw_world_segment(painter, proj, (0, 0, 0), (2.5, 0, 0))
        painter.setPen(QPen(QColor(90, 210, 120), 2))
        self._draw_world_segment(painter, proj, (0, 0, 0), (0, 2.5, 0))
        painter.setPen(QPen(QColor(90, 140, 240), 2))
        self._draw_world_segment(painter, proj, (0, 0, 0), (0, 0, 2.5))

    def _draw_world_segment(self, painter, proj, a, b) -> None:
        seg = clip_segment_near(a, b, proj)
        if seg:
            painter.drawLine(QPointF(*seg[0]), QPointF(*seg[1]))

    def _draw_boxes(self, painter: QPainter, proj: Projector, boxes) -> None:
        eye = proj.eye
        light = LIGHT_DIR
        drawables = []
        for box in boxes:
            base = palette_color(box.handle or box.name)
            selected = box.handle == self._selected
            for idx, normal in box.faces:
                center = mul(add(add(box.verts[idx[0]], box.verts[idx[1]]),
                                 add(box.verts[idx[2]], box.verts[idx[3]])), 0.25)
                if sum(n * (e - c) for n, e, c in zip(normal, eye, center)) <= 0:
                    continue  # back-facing
                poly = [proj.project(box.verts[i]) for i in idx]
                if any(p is None for p in poly):
                    continue
                lambert = max(0.0, sum(n * l for n, l in zip(normal, light)))
                shade = 0.38 + 0.62 * lambert
                color = QColor(
                    min(255, int(base[0] * shade)),
                    min(255, int(base[1] * shade)),
                    min(255, int(base[2] * shade)),
                )
                depth = sum(p[2] for p in poly) / 4.0
                drawables.append((depth, [QPointF(p[0], p[1]) for p in poly], color, selected, box))
        drawables.sort(key=lambda d: d[0], reverse=True)
        for _depth, pts, color, _selected, _box in drawables:  # noqa: B007
            painter.setPen(QPen(color.darker(140), 0.8))
            painter.setBrush(QBrush(color))
            painter.drawPolygon(QPolygonF(pts))

        # Outline the selected entity on top so it is always readable.
        for box in boxes:
            if box.handle != self._selected:
                continue
            painter.setPen(QPen(QColor(255, 220, 110), 2.2))
            for a, b in CUBE_EDGES:
                seg = clip_segment_near(box.verts[a], box.verts[b], proj)
                if seg:
                    painter.drawLine(QPointF(*seg[0]), QPointF(*seg[1]))

    def _draw_gizmo(self, painter: QPainter, proj: Projector, boxes) -> None:
        for box in boxes:
            if box.handle != self._selected:
                continue
            origin = box.position
            reach = 1.6 * max(0.5, max(abs(s) for s in box.scale))
            axes = (
                ((reach, 0, 0), QColor(235, 85, 85), "X"),
                ((0, reach, 0), QColor(90, 215, 120), "Y"),
                ((0, 0, reach), QColor(95, 145, 245), "Z"),
            )
            for direction, color, label in axes:
                tip = add(origin, direction)
                painter.setPen(QPen(color, 2.5))
                seg = clip_segment_near(origin, tip, proj)
                if not seg:
                    continue
                painter.drawLine(QPointF(*seg[0]), QPointF(*seg[1]))
                painter.setPen(QPen(color, 1))
                painter.setFont(QFont(self.font().family(), 10, QFont.Weight.Bold))
                painter.drawText(QPointF(seg[1][0] + 6, seg[1][1] - 4), label)
            # Ground shadow dot to anchor the entity visually.
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(QBrush(QColor(0, 0, 0, 120)))
            ground = (origin[0], 0.0, origin[2])
            gp = proj.project(ground)
            if gp is not None:
                radius = max(3.0, 0.5 * proj.focal * max(abs(s) for s in box.scale) / max(gp[2], NEAR_PLANE))
                painter.drawEllipse(QPointF(gp[0], gp[1]), radius, radius * 0.5)

    def _draw_overlay(self, painter: QPainter, boxes) -> None:
        painter.setPen(QPen(QColor(200, 206, 218), 1))
        painter.setFont(QFont(self.font().family(), 9))
        sel = next((b for b in boxes if b.handle == self._selected), None)
        lines = [
            f"3D view · CPU software renderer · {len(boxes)} entities",
            f"Selected: {sel.name} ({sel.handle})" if sel else "Selected: none",
            "Drag: orbit · Right-drag: pan · Wheel: zoom · Drag entity: move · Shift+drag: height · F: focus",
        ]
        self._stats = lines[0]
        for i, text in enumerate(lines):
            painter.drawText(12, 20 + i * 16, text)

    # ------------------------------------------------------------- mouse
    def mousePressEvent(self, event) -> None:  # noqa: N802 (Qt override)
        self.setFocus()
        pos = event.position()
        self._last = (pos.x(), pos.y())
        self._moved = False
        if event.button() in (Qt.MouseButton.RightButton, Qt.MouseButton.MiddleButton):
            self._drag = DRAG_PAN
            event.accept()
            return
        if event.button() != Qt.MouseButton.LeftButton:
            return
        handle = self._pick(pos)
        if handle is None:
            self._drag = DRAG_ORBIT
            self.select(None)
            return
        self._selected = handle
        self.entity_selected.emit(handle)
        self._drag_handle = handle
        self._drag = DRAG_LIFT if event.modifiers() & Qt.KeyboardModifier.ShiftModifier else DRAG_MOVE
        box = next((b for b in self._current_boxes() if b.handle == handle), None)
        if box is None:
            self._drag = DRAG_ORBIT
            return
        self._start_pos = box.position
        proj = self._projector()
        hit = proj.ray_plane_hit(pos.x(), pos.y(), box.position[1])
        self._start_hit = hit if hit is not None else box.position
        self._start_mouse_y = pos.y()
        self._lift_scale = self.camera.distance / proj.focal
        self.update()

    def mouseMoveEvent(self, event) -> None:  # noqa: N802 (Qt override)
        if self._drag == DRAG_NONE:
            return
        pos = event.position()
        dx = pos.x() - self._last[0]
        dy = pos.y() - self._last[1]
        self._last = (pos.x(), pos.y())
        if abs(dx) + abs(dy) > 0:
            self._moved = True
        if self._drag == DRAG_ORBIT:
            self.camera.orbit(-dx * 0.008, dy * 0.006)
        elif self._drag == DRAG_PAN:
            self.camera.pan(dx, dy, self.height())
        elif self._drag == DRAG_MOVE and self._drag_handle is not None:
            hit = self._projector().ray_plane_hit(pos.x(), pos.y(), self._start_pos[1])
            if hit is not None:
                delta = sub(hit, self._start_hit)
                new = (self._start_pos[0] + delta[0], self._start_pos[1], self._start_pos[2] + delta[2])
                self._overrides[self._drag_handle] = new
        elif self._drag == DRAG_LIFT and self._drag_handle is not None:
            new_y = self._start_pos[1] + (self._start_mouse_y - pos.y()) * self._lift_scale
            x, _y, z = self._overrides.get(self._drag_handle, self._start_pos)
            self._overrides[self._drag_handle] = (x, new_y, z)
        self.update()
        event.accept()

    def mouseReleaseEvent(self, event) -> None:  # noqa: N802 (Qt override)
        if event.button() in (Qt.MouseButton.RightButton, Qt.MouseButton.MiddleButton, Qt.MouseButton.LeftButton):
            if self._drag in (DRAG_MOVE, DRAG_LIFT) and self._drag_handle is not None:
                pos = self._overrides.pop(self._drag_handle, None)
                if pos is not None and self._moved and pos != self._start_pos:
                    self.entity_moved.emit(self._drag_handle, pos[0], pos[1], pos[2])
            self._drag = DRAG_NONE
            self._drag_handle = None
            event.accept()
            return
        super().mouseReleaseEvent(event)

    def mouseDoubleClickEvent(self, event) -> None:  # noqa: N802 (Qt override)
        if event.button() != Qt.MouseButton.LeftButton:
            return
        pos = event.position()
        handle = self._pick(pos)
        if handle is not None:
            self._selected = handle
            self.entity_selected.emit(handle)
            self.focus_selected()
            return
        hit = self._projector().ray_plane_hit(pos.x(), pos.y(), 0.0)
        if hit is not None:
            self.entity_added.emit(hit[0], hit[2])

    def wheelEvent(self, event) -> None:  # noqa: N802 (Qt override)
        steps = event.angleDelta().y() / 120.0
        if steps:
            self.camera.zoom(math.pow(0.9, steps))
            self.update()
        event.accept()

    def keyPressEvent(self, event) -> None:  # noqa: N802 (Qt override)
        if event.key() == Qt.Key.Key_F:
            self.focus_selected()
        elif event.key() == Qt.Key.Key_Home:
            self.frame_all()
        else:
            super().keyPressEvent(event)
