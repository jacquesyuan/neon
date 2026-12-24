from __future__ import annotations

import math
import os
import sys
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parent))

from scene3d import (
    OrbitCamera,
    Projector,
    build_box,
    quat_from_euler_deg,
    quat_normalize,
    quat_rotate,
    quat_to_euler_deg,
    point_in_polygon,
    clip_segment_near,
)


def close(a, b, eps=1e-6):
    return all(abs(x - y) < eps for x, y in zip(a, b))


class MathTest(unittest.TestCase):
    def test_quaternion_rotates_x_to_y_about_z(self) -> None:
        q = quat_from_euler_deg(0, 0, 90)
        self.assertTrue(close(quat_rotate(q, (1, 0, 0)), (0, 1, 0), 1e-9))

    def test_euler_round_trip(self) -> None:
        for angles in [(10, 20, 30), (-45, 60, 15), (0, 0, 0), (89, -30, 170)]:
            back = quat_to_euler_deg(quat_from_euler_deg(*angles))
            self.assertTrue(close(back, angles, 1e-6), (angles, back))

    def test_quaternion_normalize_zero_is_identity(self) -> None:
        self.assertEqual(quat_normalize((0, 0, 0, 0)), (0.0, 0.0, 0.0, 1.0))

    def test_projector_centres_target(self) -> None:
        cam = OrbitCamera(target=(1, 2, 3))
        proj = Projector.for_camera(cam, 800, 600)
        sx, sy, depth = proj.project((1, 2, 3))
        self.assertAlmostEqual(sx, 400)
        self.assertAlmostEqual(sy, 300)
        self.assertGreater(depth, 0)

    def test_ray_plane_hit_inverts_projection(self) -> None:
        cam = OrbitCamera(target=(0, 0, 0))
        proj = Projector.for_camera(cam, 800, 600)
        target_point = (3.0, 0.0, -2.0)
        sx, sy, _ = proj.project(target_point)
        hit = proj.ray_plane_hit(sx, sy, 0.0)
        self.assertTrue(close(hit, target_point, 1e-6), hit)

    def test_behind_camera_is_not_projected(self) -> None:
        cam = OrbitCamera(target=(0, 0, 0), distance=10)
        proj = Projector.for_camera(cam, 800, 600)
        _right, _up, forward = cam.basis()
        behind = sub_vec(cam.eye(), tuple(5 * f for f in forward))
        self.assertIsNone(proj.project(behind))

    def test_near_plane_clipping_keeps_visible_part(self) -> None:
        cam = OrbitCamera(target=(0, 0, 0), distance=10)
        proj = Projector.for_camera(cam, 800, 600)
        seg = clip_segment_near((0, 0, 0), sub_vec(cam.eye(), (0, 0, 20)), proj)
        self.assertIsNotNone(seg)

    def test_box_vertices_follow_transform(self) -> None:
        box = build_box({
            "handle": "h", "name": "n",
            "transform": {"position": [5, 1, -2], "rotation": [0, 0, 0, 1], "scale": [2, 2, 2]},
        })
        xs = [v[0] for v in box.verts]
        self.assertAlmostEqual(min(xs), 4.0)
        self.assertAlmostEqual(max(xs), 6.0)
        self.assertTrue(close(box.position, (5, 1, -2)))

    def test_malformed_transform_gets_defaults(self) -> None:
        box = build_box({"handle": "x", "transform": {"position": ["bad"], "rotation": None, "scale": 7}})
        self.assertIsNotNone(box)
        self.assertTrue(close(box.position, (0, 0, 0)))
        self.assertIsNone(build_box(None))

    def test_point_in_polygon(self) -> None:
        square = [(0, 0), (10, 0), (10, 10), (0, 10)]
        self.assertTrue(point_in_polygon(5, 5, square))
        self.assertFalse(point_in_polygon(15, 5, square))


def sub_vec(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


if __name__ == "__main__":
    unittest.main()
