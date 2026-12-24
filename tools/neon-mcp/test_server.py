from __future__ import annotations

import io
import json
import os
import queue
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
CLI = Path(os.environ.get("NEON_TEST_CLI", HERE.parents[1] / "build" / "dev" / "neon"))


class NeonMcpTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory(prefix="neon-mcp-test-")
        os.environ["NEON_PROJECT_DIR"] = self.tmp.name
        os.environ["NEON_CLI"] = str(CLI)
        import importlib
        import server
        self.server = importlib.reload(server)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_version_and_doctor(self) -> None:
        self.assertTrue(self.server.engine_version()["ok"])
        doctor = self.server.doctor()
        self.assertTrue(doctor["ok"])
        self.assertIn("gpu_status", doctor["data"])

    def test_scene_lifecycle(self) -> None:
        s = self.server
        created = s.scene_create("Demo", "demo.scene.json")
        self.assertTrue(created["ok"])
        self.assertTrue(s.scene_current()["open"])
        # Compare canonical paths: on Windows TEMP may contain 8.3 short names
        # (RUNNER~1) and on macOS /var resolves to /private/var.
        self.assertEqual(s.scene_current()["open_scene"], str((Path(self.tmp.name) / "demo.scene.json").resolve()))
        added = s.scene_add_entity("demo.scene.json", "crate", position=[1, 0, 2])
        self.assertTrue(added["ok"], added)
        self.assertEqual(added["entity"]["transform"]["position"], [1.0, 0.0, 2.0])
        handle = added["entity"]["handle"]
        moved = s.scene_set_entity_transform("demo.scene.json", handle, position=[5, 0, -1], scale=[2, 2, 2])
        self.assertTrue(moved["ok"], moved)
        inspected = s.scene_inspect("demo.scene.json")
        self.assertEqual(inspected["entity_count"], 2)
        ent = [e for e in inspected["entities"] if e["handle"] == handle][0]
        self.assertEqual(ent["transform"]["position"], [5.0, 0.0, -1.0])
        self.assertEqual(ent["transform"]["scale"], [2.0, 2.0, 2.0])
        self.assertTrue(s.scene_validate("demo.scene.json")["ok"])
        self.assertTrue(s.scene_remove_entity("demo.scene.json", handle)["ok"])
        self.assertEqual(s.scene_inspect("demo.scene.json")["entity_count"], 1)

    def test_entity_edits_before_scene_create_are_refused_cleanly(self) -> None:
        s = self.server
        target = Path(self.tmp.name) / "never.scene.json"
        self.assertFalse(s.scene_current()["open"])

        add = s.scene_add_entity("never.scene.json", "premature", position=[1, 2, 3])
        self.assertFalse(add["ok"])
        self.assertIn("scene_create", add["error"])
        self.assertIn("scene_open", add["error"])
        self.assertFalse(target.exists(), "must not create a scene file when adding entities first")

        for result in (
            s.scene_set_entity_transform("never.scene.json", "1", position=[0, 0, 0]),
            s.scene_set_entity_name("never.scene.json", "1", "renamed"),
            s.scene_remove_entity("never.scene.json", "1"),
        ):
            self.assertFalse(result["ok"])
            self.assertIn("error", result)
        self.assertFalse(target.exists())

        # Reading a missing scene also reports structured errors rather than raising.
        inspected = s.scene_inspect("never.scene.json")
        self.assertFalse(inspected["ok"])
        self.assertIn("error", inspected)

    def test_scene_open_required_for_existing_scenes_and_scene_switching(self) -> None:
        s = self.server
        # Create a scene on disk directly via the CLI (bypassing scene_create),
        # simulating a pre-existing project scene that the MCP session has not opened.
        external = Path(self.tmp.name) / "external.scene.json"
        proc = subprocess.run(
            [str(CLI), "scene", "create", "External", str(external), "--json"],
            capture_output=True, text=True, check=True,
        )
        self.assertTrue(proc.stdout)
        self.assertFalse(s.scene_current()["open"])

        # Existing on disk is not enough: it must be opened in this session first.
        refused = s.scene_add_entity("external.scene.json", "too_early")
        self.assertFalse(refused["ok"])
        self.assertEqual(s.scene_inspect("external.scene.json")["entity_count"], 1)

        # Opening a missing or invalid file returns ok=False and does not open anything.
        missing = s.scene_open("does_not_exist.scene.json")
        self.assertFalse(missing["ok"])
        self.assertIn("error", missing)
        bad = Path(self.tmp.name) / "bad.scene.json"
        bad.write_text('{"format": "not-a-scene"}', encoding="utf-8")
        self.assertFalse(s.scene_open("bad.scene.json")["ok"])
        self.assertFalse(s.scene_current()["open"])

        opened = s.scene_open("external.scene.json")
        self.assertTrue(opened["ok"], opened)
        self.assertEqual(opened["entity_count"], 1)
        self.assertTrue(s.scene_add_entity("external.scene.json", "after_open")["ok"])
        self.assertEqual(s.scene_inspect("external.scene.json")["entity_count"], 2)

        # Creating another scene switches the open scene; editing the first requires scene_open.
        self.assertTrue(s.scene_create("Second", "second.scene.json")["ok"])
        self.assertFalse(s.scene_add_entity("external.scene.json", "wrong_target")["ok"])
        self.assertEqual(s.scene_inspect("external.scene.json")["entity_count"], 2)
        self.assertEqual(s.scene_inspect("second.scene.json")["entity_count"], 1)
        self.assertTrue(s.scene_open("external.scene.json")["ok"])
        self.assertTrue(s.scene_add_entity("external.scene.json", "right_target")["ok"])
        self.assertEqual(s.scene_inspect("external.scene.json")["entity_count"], 3)

    def test_failed_scene_create_does_not_mark_existing_file_open(self) -> None:
        s = self.server
        self.assertTrue(s.scene_create("First", "first.scene.json")["ok"])
        dup = s.scene_create("Dup", "first.scene.json")
        self.assertFalse(dup["ok"])
        # The previously open scene stays open and unchanged.
        self.assertTrue(s.scene_current()["open"])
        self.assertTrue(s.scene_add_entity("first.scene.json", "still_open")["ok"])

    def test_blank_line_filter_stream(self) -> None:
        raw_payload = (
            b'\n   \r\n\t\n'
            b'{"jsonrpc":"2.0","id":1,"method":"ping"}\n'
            b'\r\n'
            b'{"jsonrpc":"2.0","method":"notifications/cancelled","params":{}}'
        )
        stdin = io.TextIOWrapper(io.BytesIO(raw_payload), encoding="utf-8")
        filtered = self.server._filter_blank_lines_from_stdin(stdin)
        self.assertIs(filtered._original, stdin)
        # Read with a tiny buffer to exercise partial-chunk reads across lines.
        chunks: list[str] = []
        while True:
            chunk = filtered.buffer.read(7)
            if not chunk:
                break
            chunks.append(chunk.decode("utf-8"))
        lines = "".join(chunks).splitlines()
        self.assertEqual(len(lines), 2)
        self.assertEqual(json.loads(lines[0])["id"], 1)
        self.assertEqual(json.loads(lines[1])["method"], "notifications/cancelled")

    def test_stdio_subprocess_ignores_newlines_and_enforces_scene_order(self) -> None:
        env = dict(os.environ)
        env["PYTHONIOENCODING"] = "utf-8"
        proc = subprocess.Popen(
            [sys.executable, str(HERE / "server.py"), "--transport", "stdio"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            env=env,
            cwd=self.tmp.name,
        )
        messages: queue.Queue[dict] = queue.Queue()
        stderr_lines: list[str] = []

        def read_stdout() -> None:
            assert proc.stdout is not None
            for raw in iter(proc.stdout.readline, b""):
                text = raw.decode("utf-8", errors="replace").strip()
                if not text:
                    continue
                try:
                    messages.put(json.loads(text))
                except json.JSONDecodeError:
                    messages.put({"__non_json__": text})

        def read_stderr() -> None:
            assert proc.stderr is not None
            for raw in iter(proc.stderr.readline, b""):
                stderr_lines.append(raw.decode("utf-8", errors="replace"))

        t_out = threading.Thread(target=read_stdout, daemon=True)
        t_err = threading.Thread(target=read_stderr, daemon=True)
        t_out.start()
        t_err.start()

        pending: dict[int, dict] = {}
        others: list[dict] = []

        def drain(msg_id: int, timeout: float = 30.0) -> dict:
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                if msg_id in pending:
                    return pending.pop(msg_id)
                remaining = max(0.01, min(0.05, deadline - time.monotonic()))
                try:
                    msg = messages.get(timeout=remaining)
                except queue.Empty:
                    continue
                if msg.get("id") in pending or "id" not in msg:
                    others.append(msg)
                else:
                    pending[msg["id"]] = msg
            raise AssertionError(f"timed out waiting for id {msg_id}; got {pending}, {others}; stderr={stderr_lines}")

        def send_raw(data: str) -> None:
            assert proc.stdin is not None
            proc.stdin.write(data.encode("utf-8"))
            proc.stdin.flush()

        def send(obj: dict) -> None:
            send_raw(json.dumps(obj) + "\n")

        def call_tool(call_id: int, name: str, arguments: dict) -> dict:
            send({"jsonrpc": "2.0", "id": call_id, "method": "tools/call",
                  "params": {"name": name, "arguments": arguments}})
            resp = drain(call_id)
            self.assertNotIn("error", resp, f"JSON-RPC error for {name}: {resp}")
            result = resp["result"]
            self.assertFalse(result.get("isError", False), f"tool reported error for {name}: {result}")
            text_blocks = [c["text"] for c in result.get("content", []) if c.get("type") == "text"]
            return json.loads(text_blocks[0]) if text_blocks else result

        try:
            # Bare newlines before and between JSON-RPC messages used to trigger
            # `input_value='\n'` validation errors and notifications/message errors.
            send_raw("\n\r\n   \n")
            send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
                "protocolVersion": "2024-11-05",
                "capabilities": {},
                "clientInfo": {"name": "test", "version": "1.0"},
            }})
            init_resp = drain(1)
            self.assertIn("result", init_resp, init_resp)
            send({"jsonrpc": "2.0", "method": "notifications/initialized"})
            send_raw("\n\n")

            send({"jsonrpc": "2.0", "id": 2, "method": "tools/list", "params": {}})
            tools_resp = drain(2)
            tool_names = {t["name"] for t in tools_resp["result"]["tools"]}
            self.assertIn("scene_open", tool_names)
            self.assertIn("scene_current", tool_names)

            # Wrong order over real MCP stdio: add entity before scene_create/scene_open.
            early = call_tool(3, "scene_add_entity", {"path": "early.scene.json", "name": "too_early"})
            self.assertFalse(early["ok"])
            self.assertIn("scene_create", early["error"])
            self.assertFalse((Path(self.tmp.name) / "early.scene.json").exists())

            # Correct order: scene_create then scene_add_entity succeeds.
            created = call_tool(4, "scene_create", {"name": "Live", "path": "live.scene.json"})
            self.assertTrue(created["ok"], created)
            added = call_tool(5, "scene_add_entity", {"path": "live.scene.json", "name": "box"})
            self.assertTrue(added["ok"], added)

            send_raw("\n   \n")
            # Give any stray async notifications a brief chance to arrive.
            time.sleep(0.2)
            all_received = list(others)
            while True:
                try:
                    all_received.append(messages.get_nowait())
                except queue.Empty:
                    break
            self.assertFalse(
                any(m.get("method") == "notifications/message" for m in all_received),
                f"unexpected MCP error log notifications: {all_received}",
            )
            self.assertFalse(
                any("Received exception from stream" in line or "input_value" in line for line in stderr_lines),
                f"unexpected stream exceptions on stderr: {stderr_lines}",
            )
        finally:
            if proc.stdin:
                try:
                    proc.stdin.close()
                except OSError:
                    pass
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=10)
            if proc.stdout:
                proc.stdout.close()
            if proc.stderr:
                proc.stderr.close()

    def test_rejects_paths_outside_project(self) -> None:
        with self.assertRaises(ValueError):
            self.server.scene_validate("../../etc/passwd")

    def test_rejects_non_finite_values(self) -> None:
        self.server.scene_create("X", "x.scene.json")
        with self.assertRaises(ValueError):
            self.server.scene_add_entity("x.scene.json", "bad", position=[float("nan"), 0, 0])

    def test_invalid_edit_leaves_file_unchanged(self) -> None:
        s = self.server
        s.scene_create("Keep", "keep.scene.json")
        before = (Path(self.tmp.name) / "keep.scene.json").read_text()
        target = Path(self.tmp.name) / "keep.scene.json"
        # Corrupt the scene's format so the engine rejects the rewritten file.
        data = json.loads(before)
        data["format"] = "wrong"
        result = s._write_scene_validated(target, data)
        self.assertFalse(result["ok"])
        self.assertEqual(target.read_text(), before)

    def test_audio_test_writes_wav_in_project(self) -> None:
        result = self.server.audio_test(seconds=0.1)
        self.assertTrue(result["ok"], result)
        self.assertTrue((Path(self.tmp.name) / "neon-mcp-audio.wav").is_file())


class NeonMcpExtraTest(NeonMcpTest):
    def test_rename_and_list_scenes(self) -> None:
        s = self.server
        s.scene_create("Named", "sub/named.scene.json")
        added = s.scene_add_entity("sub/named.scene.json", "old")
        renamed = s.scene_set_entity_name("sub/named.scene.json", added["entity"]["handle"], "new")
        self.assertTrue(renamed["ok"], renamed)
        self.assertEqual(renamed["entity"]["name"], "new")
        self.assertFalse(s.scene_set_entity_name("sub/named.scene.json", "1", "bad\x07")["ok"])
        listing = s.project_list_scenes()
        self.assertIn("sub/named.scene.json", listing["scenes"])

    def test_main_rejects_bad_transport(self) -> None:
        import server
        with self.assertRaises(SystemExit):
            server.main(["--transport", "carrier-pigeon"])


if __name__ == "__main__":
    unittest.main()
