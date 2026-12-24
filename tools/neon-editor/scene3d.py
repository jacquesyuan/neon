"""Pure-Python 3D math for the NEON editor viewport (no Qt dependency).

NEON is a CPU-only engine, so the editor's 3D view is a software renderer:
transforms are applied on the CPU and boxes are projected with a pinhole
camera and painter's-algorithm face sorting. Everything here is plain
functions over tuples so it can be unit-tested headlessly and reused by the
MCP server if needed.

Conventions: right-handed world, Y is up, the ground plane is y = 0.
Quaternions are (x, y, z, w), matching the scene JSON format.
"""

from __future__ import annotations

import math
from dataclasses import dataclass, field
from typing import Iterable, Sequence

Vec3 = tuple[float, float, float]
Quat = tuple[float, float, float, float]

UP: Vec3 = (0.0, 1.0, 0.0)
NEAR_PLANE = 0.05

# Unit cube centred on the origin, edge length 1.
CUBE_VERTS: tuple[Vec3, ...] = tuple(
    (x * 0.5, y * 0.5, z * 0.5) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)
)
# Vertex index layout: idx = (x_bit << 2) | (y_bit << 1) | z_bit with bit=1 meaning +.
# Each face: (four vertex indices in winding order, local outward normal).
CUBE_FACES: tuple[tuple[tuple[int, int, int, int], Vec3], ...] = (
    ((4, 5, 7, 6), (1.0, 0.0, 0.0)),   # +X
    ((0, 2, 3, 1), (-1.0, 0.0, 0.0)),  # -X
    ((2, 6, 7, 3), (0.0, 1.0, 0.0)),   # +Y
    ((0, 1, 5, 4), (0.0, -1.0, 0.0)),  # -Y
    ((1, 3, 7, 5), (0.0, 0.0, 1.0)),   # +Z
    ((0, 4, 6, 2), (0.0, 0.0, -1.0)),  # -Z
)
CUBE_EDGES: tuple[tuple[int, int], ...] = tuple(
    (a, b)
    for a in range(8)
    for b in range(a + 1, 8)
    if sum(1 for i in range(3) if ((a >> i) & 1) != ((b >> i) & 1)) == 1
)


# ----------------------------------------------------------------- vectors
def add(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def sub(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def mul(a: Vec3, s: float) -> Vec3:
    return (a[0] * s, a[1] * s, a[2] * s)


def dot(a: Vec3, b: Vec3) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a: Vec3, b: Vec3) -> Vec3:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def length(a: Vec3) -> float:
    return math.sqrt(dot(a, a))


def normalize(a: Vec3) -> Vec3:
    n = length(a)
    if n < 1e-12:
        return (0.0, 0.0, 0.0)
    return mul(a, 1.0 / n)


# ------------------------------------------------------------- quaternions
def quat_normalize(q: Quat) -> Quat:
    n = math.sqrt(sum(c * c for c in q))
    if n < 1e-12:
        return (0.0, 0.0, 0.0, 1.0)
    return (q[0] / n, q[1] / n, q[2] / n, q[3] / n)


def quat_rotate(q: Quat, v: Vec3) -> Vec3:
    """Rotate v by unit quaternion q: v' = v + 2w(u x v) + 2u x (u x v)."""
    u: Vec3 = (q[0], q[1], q[2])
    w = q[3]
    t = mul(cross(u, v), 2.0)
    return add(add(v, mul(t, w)), cross(u, t))


def quat_from_euler_deg(x: float, y: float, z: float) -> Quat:
    """Euler angles in degrees (XYZ intrinsic) to quaternion (x, y, z, w)."""
    rx, ry, rz = (math.radians(a) / 2.0 for a in (x, y, z))
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    return quat_normalize((
        sx * cy * cz - cx * sy * sz,
        cx * sy * cz + sx * cy * sz,
        cx * cy * sz - sx * sy * cz,
        cx * cy * cz + sx * sy * sz,
    ))


def quat_to_euler_deg(q: Quat) -> Vec3:
    """Quaternion to XYZ Euler angles in degrees (inverse of quat_from_euler_deg)."""
    x, y, z, w = quat_normalize(q)
    sinp = 2.0 * (w * y - z * x)
    sinp = max(-1.0, min(1.0, sinp))
    ry = math.asin(sinp)
    rx = math.atan2(2.0 * (w * x + y * z), 1.0 - 2.0 * (x * x + y * y))
    rz = math.atan2(2.0 * (w * z + x * y), 1.0 - 2.0 * (y * y + z * z))
    return (math.degrees(rx), math.degrees(ry), math.degrees(rz))


# ------------------------------------------------------------------ camera
@dataclass
class OrbitCamera:
    """Orbit camera around `target`. Angles are in radians."""

    target: Vec3 = (0.0, 0.0, 0.0)
    yaw: float = math.radians(35.0)
    pitch: float = math.radians(28.0)
    distance: float = 12.0
    fov_deg: float = 55.0

    MIN_PITCH = math.radians(-89.0)
    MAX_PITCH = math.radians(89.0)

    def eye(self) -> Vec3:
        cp = math.cos(self.pitch)
        offset = (
            self.distance * cp * math.sin(self.yaw),
            self.distance * math.sin(self.pitch),
            self.distance * cp * math.cos(self.yaw),
        )
        return add(self.target, offset)

    def basis(self) -> tuple[Vec3, Vec3, Vec3]:
        """Return (right, up, forward) unit vectors of the camera."""
        forward = normalize(sub(self.target, self.eye()))
        right = normalize(cross(forward, UP))
        up = cross(right, forward)
        return right, up, forward

    def focal_px(self, height_px: float) -> float:
        return (height_px / 2.0) / math.tan(math.radians(self.fov_deg) / 2.0)

    def orbit(self, d_yaw: float, d_pitch: float) -> None:
        self.yaw = (self.yaw + d_yaw) % (2 * math.pi)
        self.pitch = max(self.MIN_PITCH, min(self.MAX_PITCH, self.pitch + d_pitch))

    def zoom(self, factor: float) -> None:
        self.distance = max(0.5, min(500.0, self.distance * factor))

    def pan(self, dx_px: float, dy_px: float, height_px: float) -> None:
        """Move the target in the camera plane so the scene follows the mouse."""
        right, up, _ = self.basis()
        scale = self.distance / self.focal_px(height_px)
        self.target = add(self.target, add(mul(right, -dx_px * scale), mul(up, dy_px * scale)))

    def focus(self, point: Vec3, radius: float = 2.0) -> None:
        self.target = point
        self.distance = max(2.0, radius * 4.0)


# -------------------------------------------------------------- projection
@dataclass(frozen=True)
class Projector:
    """Projects world points to screen pixels for one camera and viewport size."""

    eye: Vec3
    right: Vec3
    up: Vec3
    forward: Vec3
    focal: float
    width: float
    height: float

    @classmethod
    def for_camera(cls, cam: OrbitCamera, width: float, height: float) -> "Projector":
        right, up, forward = cam.basis()
        return cls(cam.eye(), right, up, forward, cam.focal_px(height), float(width), float(height))

    def to_camera(self, p: Vec3) -> Vec3:
        d = sub(p, self.eye)
        return (dot(d, self.right), dot(d, self.up), dot(d, self.forward))

    def project(self, p: Vec3) -> tuple[float, float, float] | None:
        """Return (sx, sy, depth) or None when the point is behind the near plane."""
        xc, yc, zc = self.to_camera(p)
        if zc <= NEAR_PLANE:
            return None
        return (
            self.width / 2.0 + self.focal * xc / zc,
            self.height / 2.0 - self.focal * yc / zc,
            zc,
        )

    def ray(self, sx: float, sy: float) -> Vec3:
        """World-space unit direction of the ray through screen pixel (sx, sy)."""
        ax = (sx - self.width / 2.0) / self.focal
        ay = -(sy - self.height / 2.0) / self.focal
        return normalize(add(self.forward, add(mul(self.right, ax), mul(self.up, ay))))

    def ray_plane_hit(self, sx: float, sy: float, plane_y: float) -> Vec3 | None:
        """Intersect the screen ray with the horizontal plane y = plane_y."""
        d = self.ray(sx, sy)
        if abs(d[1]) < 1e-9:
            return None
        t = (plane_y - self.eye[1]) / d[1]
        if t <= 0:
            return None
        return add(self.eye, mul(d, t))


def clip_segment_near(
    a: Vec3, b: Vec3, proj: Projector
) -> tuple[tuple[float, float], tuple[float, float]] | None:
    """Project a camera-space segment, clipping it against the near plane."""
    ca = proj.to_camera(a)
    cb = proj.to_camera(b)
    za, zb = ca[2], cb[2]
    if za <= NEAR_PLANE and zb <= NEAR_PLANE:
        return None
    if za <= NEAR_PLANE or zb <= NEAR_PLANE:
        t = (NEAR_PLANE - za) / (zb - za)
        cut = (
            ca[0] + (cb[0] - ca[0]) * t,
            ca[1] + (cb[1] - ca[1]) * t,
            NEAR_PLANE,
        )
        if za <= NEAR_PLANE:
            ca = cut
        else:
            cb = cut

    def to_screen(c: Vec3) -> tuple[float, float]:
        return (
            proj.width / 2.0 + proj.focal * c[0] / c[2],
            proj.height / 2.0 - proj.focal * c[1] / c[2],
        )

    return to_screen(ca), to_screen(cb)


def point_in_polygon(px: float, py: float, poly: Sequence[tuple[float, float]]) -> bool:
    inside = False
    n = len(poly)
    j = n - 1
    for i in range(n):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > py) != (yj > py) and px < (xj - xi) * (py - yi) / ((yj - yi) or 1e-12) + xi:
            inside = not inside
        j = i
    return inside


# ---------------------------------------------------------------- entities
@dataclass
class Box:
    """A transformed unit cube ready for projection."""

    handle: str
    name: str
    verts: list[Vec3]
    center: Vec3
    position: Vec3
    rotation: Quat
    scale: Vec3
    faces: list[tuple[tuple[int, int, int, int], Vec3]] = field(default_factory=list)


def _as_floats(values: object, n: int, default: float) -> list[float]:
    out: list[float] = []
    items = list(values) if isinstance(values, (list, tuple)) else []
    for i in range(n):
        try:
            out.append(float(items[i]) if i < len(items) else default)
        except (TypeError, ValueError):
            out.append(default)
    return out


def parse_transform(entity: dict) -> tuple[Vec3, Quat, Vec3]:
    """Read position/rotation/scale from a scene entity, with safe defaults."""
    transform = entity.get("transform") if isinstance(entity.get("transform"), dict) else {}
    p = _as_floats(transform.get("position"), 3, 0.0)
    rot = _as_floats(transform.get("rotation"), 4, 0.0)
    if all(c == 0.0 for c in rot):
        rot = [0.0, 0.0, 0.0, 1.0]
    r = quat_normalize((rot[0], rot[1], rot[2], rot[3]))
    s = _as_floats(transform.get("scale"), 3, 1.0)
    return (p[0], p[1], p[2]), r, (s[0], s[1], s[2])


def build_box(entity: dict) -> Box | None:
    """Turn a scene entity into world-space cube vertices (scale -> rotate -> translate)."""
    if not isinstance(entity, dict):
        return None
    position, rotation, scale = parse_transform(entity)
    verts: list[Vec3] = []
    for v in CUBE_VERTS:
        scaled = (v[0] * scale[0], v[1] * scale[1], v[2] * scale[2])
        verts.append(add(quat_rotate(rotation, scaled), position))
    faces = [(idx, quat_rotate(rotation, n)) for idx, n in CUBE_FACES]
    return Box(
        handle=str(entity.get("handle", "")),
        name=str(entity.get("name", "<unnamed>")),
        verts=verts,
        center=position,
        position=position,
        rotation=rotation,
        scale=scale,
        faces=faces,
    )


def ground_pick_radius(box: Box) -> float:
    return max(0.25, max(abs(s) for s in box.scale) * 0.5)


def scene_bounds(boxes: Iterable[Box]) -> tuple[Vec3, float]:
    """Centre and radius of all boxes (used by 'focus all')."""
    pts = [v for b in boxes for v in b.verts]
    if not pts:
        return (0.0, 0.0, 0.0), 5.0
    lo: Vec3 = (min(p[0] for p in pts), min(p[1] for p in pts), min(p[2] for p in pts))
    hi: Vec3 = (max(p[0] for p in pts), max(p[1] for p in pts), max(p[2] for p in pts))
    centre: Vec3 = mul(add(lo, hi), 0.5)
    radius = max(1.0, length(sub(hi, lo)) / 2.0)
    return centre, radius


def palette_color(key: str) -> tuple[int, int, int]:
    """Stable colour per entity; uses a simple string hash (not Python's randomised hash)."""
    h = 2166136261
    for ch in key:
        h = ((h ^ ord(ch)) * 16777619) & 0xFFFFFFFF
    hue = (h % 360) / 360.0
    # HSV -> RGB with fixed saturation/value for readable pastel-ish colours.
    s, v = 0.55, 0.9
    i = int(hue * 6)
    f = hue * 6 - i
    p, q, t = v * (1 - s), v * (1 - s * f), v * (1 - s * (1 - f))
    r, g, b = [(v, t, p), (q, v, p), (p, v, t), (p, q, v), (t, p, v), (v, p, q)][i % 6]
    return (int(r * 255), int(g * 255), int(b * 255))
