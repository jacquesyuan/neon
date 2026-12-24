from __future__ import annotations

"""Interactive 2D scene viewport for the NEON editor.

The NEON engine is CPU-only and has no GPU backend, so this viewport is an
orthographic *top-down* view of the scene: entity world position ``(x, y, z)``
is projected onto the ground plane as ``(x, z)``. It is a real editor widget,
not a rendered frame -- entities are drawn as selectable markers derived from
the live scene document.

Coordinate convention used inside the QGraphicsScene:
    scene_x = world_x
    scene_y = -world_z   (so +Z points "up"/north on screen)
The QGraphicsView transform handles zoom/pan, so all geometry is stored in
world units and scaled by the view.
"""

from typing import Iterable

from PySide6.QtCore import Qt, QPoint, QPointF, Signal
from PySide6.QtGui import QBrush, QColor, QFont, QPainter, QPen
from PySide6.QtWidgets import (
    QGraphicsEllipseItem,
    QGraphicsItem,
    QGraphicsLineItem,
    QGraphicsScene,
    QGraphicsSimpleTextItem,
    QGraphicsView,
)

# Stable, readable entity colors (cycled by hash so the same entity keeps its
# color across reloads).
_PALETTE = [
    QColor("#5b8def"),
    QColor("#46c08a"),
    QColor("#e0a458"),
    QColor("#c569d6"),
    QColor("#4fc3dc"),
    QColor("#e0707a"),
    QColor("#9ccc65"),
    QColor("#b0a4e3"),
]


class SceneViewport(QGraphicsView):
    """Top-down, pannable/zoomable scene editor with selectable entities."""

    #: Emitted when the user clicks an entity marker. Carries the entity handle.
    entity_selected = Signal(str)
    #: Emitted on double-click of empty ground. Carries world (x, z).
    entity_added = Signal(float, float)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setScene(QGraphicsScene(self))
        self.setRenderHint(QPainter.RenderHint.Antialiasing)
        self.setBackgroundBrush(QBrush(QColor("#0e0f13")))
        self.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.setVerticalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.setDragMode(QGraphicsView.DragMode.NoDrag)
        self.setTransformationAnchor(QGraphicsView.ViewportAnchor.AnchorUnderMouse)

        self._entities: dict[str, dict] = {}
        self._selected: str | None = None
        self._grid_step = 1.0
        self._grid_extent = 50
        self._default_scale = 40.0
        self._panning = False
        self._pan_last = QPoint()

        self._draw_grid()
        self.reset_view()

    # ------------------------------------------------------------------ grid
    def _draw_grid(self) -> None:
        scene = self.scene()
        step = self._grid_step
        ext = self._grid_extent
        positions = [i * step for i in range(-ext, ext + 1, max(1, int(step)))]
        for j in positions:
            major = abs(j) % 10 == 0
            pen = QPen(QColor(58, 64, 76) if major else QColor(34, 38, 46))
            pen.setWidthF(0.05 if major else 0.02)
            # Vertical world line at x=j -> scene (j, z from -ext..ext).
            v = QGraphicsLineItem(j, ext, j, -ext)
            v.setPen(pen)
            v.setZValue(0)
            v.setAcceptedMouseButtons(Qt.MouseButton.NoButton)
            scene.addItem(v)
            # Horizontal world line at z=j -> scene y=-j.
            h = QGraphicsLineItem(-ext, -j, ext, -j)
            h.setPen(pen)
            h.setZValue(0)
            h.setAcceptedMouseButtons(Qt.MouseButton.NoButton)
            scene.addItem(h)

        # World axes for orientation.
        axis_pen = QPen(QColor(120, 130, 150))
        axis_pen.setWidthF(0.06)
        x_axis = QGraphicsLineItem(-ext, 0, ext, 0)
        x_axis.setPen(axis_pen)
        x_axis.setZValue(1)
        x_axis.setAcceptedMouseButtons(Qt.MouseButton.NoButton)
        scene.addItem(x_axis)
        z_axis = QGraphicsLineItem(0, ext, 0, -ext)
        z_axis.setPen(axis_pen)
        z_axis.setZValue(1)
        z_axis.setAcceptedMouseButtons(Qt.MouseButton.NoButton)
        scene.addItem(z_axis)

    # -------------------------------------------------------------- entities
    @staticmethod
    def _color_for(key: str) -> QColor:
        return _PALETTE[abs(hash(key)) % len(_PALETTE)]

    def set_entities(self, entities: Iterable[dict]) -> None:
        """Replace the displayed entities from a list of scene-entity dicts."""
        self.scene().clear()
        self._entities = {}
        self._selected = None
        self._draw_grid()
        count = 0
        for entity in entities:
            if not isinstance(entity, dict):
                continue
            handle = str(entity.get("handle", ""))
            name = str(entity.get("name", "<unnamed>"))
            transform = entity.get("transform") or {}
            pos = transform.get("position", [0.0, 0.0, 0.0]) if isinstance(transform, dict) else [0.0, 0.0, 0.0]
            scale = transform.get("scale", [1.0, 1.0, 1.0]) if isinstance(transform, dict) else [1.0, 1.0, 1.0]
            try:
                x, _y, z = [float(v) for v in (list(pos) + [0.0, 0.0, 0.0])[:3]]
            except (TypeError, ValueError):
                x = z = 0.0
            try:
                sx, sy, sz = [float(v) for v in (list(scale) + [1.0, 1.0, 1.0])[:3]]
            except (TypeError, ValueError):
                sx = sy = sz = 1.0
            scale_mag = max(0.4, (abs(sx) + abs(sy) + abs(sz)) / 3.0)
            self._add_entity(handle, name, x, z, scale_mag)
            count += 1
        return count

    def _add_entity(self, handle: str, name: str, world_x: float, world_z: float, scale_mag: float) -> None:
        scene = self.scene()
        r = 0.4 * scale_mag
        ex, ey = world_x, -world_z

        ellipse = QGraphicsEllipseItem(ex - r, ey - r, 2 * r, 2 * r)
        ellipse.setBrush(self._color_for(handle or name or "?"))
        ellipse.setPen(QPen(QColor(255, 255, 255), 0.04))
        ellipse.setZValue(2)
        ellipse.setData(Qt.ItemDataRole.UserRole, handle)
        scene.addItem(ellipse)

        ring = QGraphicsEllipseItem(ex - r * 1.4, ey - r * 1.4, 2 * r * 1.4, 2 * r * 1.4)
        ring.setPen(QPen(QColor(150, 205, 255), 0.08, Qt.PenStyle.DashLine))
        ring.setBrush(QBrush(Qt.BrushStyle.NoBrush))
        ring.setZValue(3)
        ring.setVisible(False)
        ring.setData(Qt.ItemDataRole.UserRole, handle)
        ring.setAcceptedMouseButtons(Qt.MouseButton.NoButton)
        scene.addItem(ring)

        label = QGraphicsSimpleTextItem(name)
        label.setBrush(QColor(206, 212, 224))
        font = QFont("sans-serif")
        font.setPointSizeF(0.32)
        label.setFont(font)
        label.setPos(ex + r + 0.1, ey - r)
        label.setZValue(4)
        label.setData(Qt.ItemDataRole.UserRole, handle)
        label.setAcceptedMouseButtons(Qt.MouseButton.NoButton)
        scene.addItem(label)

        self._entities[handle] = {"ellipse": ellipse, "ring": ring, "label": label, "r": r}

    def clear(self) -> None:
        self.scene().clear()
        self._entities = {}
        self._selected = None
        self._draw_grid()

    # ------------------------------------------------------------ selection
    def select(self, handle: str | None) -> None:
        """Visually select an entity (no signal). Pass ``None`` to deselect."""
        if self._selected is not None and self._selected in self._entities:
            self._paint_normal(self._selected)
        self._selected = handle
        if handle is not None and handle in self._entities:
            self._paint_selected(handle)
            self.ensureVisible(self._entities[handle]["ellipse"], 1.0, 1.0)

    @property
    def selected_handle(self) -> str | None:
        return self._selected

    def _paint_selected(self, handle: str) -> None:
        info = self._entities[handle]
        info["ring"].setVisible(True)
        info["ellipse"].setPen(QPen(QColor(150, 205, 255), 0.1))

    def _paint_normal(self, handle: str) -> None:
        info = self._entities[handle]
        info["ring"].setVisible(False)
        info["ellipse"].setPen(QPen(QColor(255, 255, 255), 0.04))

    # --------------------------------------------------------------- events
    def reset_view(self) -> None:
        self.resetTransform()
        self.scale(self._default_scale, self._default_scale)
        self.centerOn(0, 0)

    def wheelEvent(self, event) -> None:  # noqa: N802 (Qt override)
        factor = 1.15 if event.angleDelta().y() > 0 else 1.0 / 1.15
        self.scale(factor, factor)

    def mousePressEvent(self, event) -> None:  # noqa: N802 (Qt override)
        if event.button() in (Qt.MouseButton.RightButton, Qt.MouseButton.MiddleButton):
            self._panning = True
            self._pan_last = event.pos()
            self.setCursor(Qt.CursorShape.ClosedHandCursor)
            event.accept()
            return
        if event.button() == Qt.MouseButton.LeftButton:
            item = self.itemAt(event.pos())
            handle = item.data(Qt.ItemDataRole.UserRole) if item is not None else None
            self.select(handle)
            if handle is not None:
                self.entity_selected.emit(handle)
        super().mousePressEvent(event)

    def mouseMoveEvent(self, event) -> None:  # noqa: N802 (Qt override)
        if self._panning:
            delta = event.pos() - self._pan_last
            self._pan_last = event.pos()
            self.horizontalScrollBar().setValue(self.horizontalScrollBar().value() - delta.x())
            self.verticalScrollBar().setValue(self.verticalScrollBar().value() - delta.y())
            event.accept()
            return
        super().mouseMoveEvent(event)

    def mouseReleaseEvent(self, event) -> None:  # noqa: N802 (Qt override)
        if self._panning and event.button() in (Qt.MouseButton.RightButton, Qt.MouseButton.MiddleButton):
            self._panning = False
            self.setCursor(Qt.CursorShape.ArrowCursor)
            event.accept()
            return
        super().mouseReleaseEvent(event)

    def mouseDoubleClickEvent(self, event) -> None:  # noqa: N802 (Qt override)
        item = self.itemAt(event.pos())
        if item is None or item.data(Qt.ItemDataRole.UserRole) is None:
            scene_pt = self.mapToScene(event.pos())
            self.entity_added.emit(scene_pt.x(), -scene_pt.y())
        super().mouseDoubleClickEvent(event)
