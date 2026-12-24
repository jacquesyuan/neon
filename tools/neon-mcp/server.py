#!/usr/bin/env python3
"""NEON MCP server.

Exposes the NEON engine CLI and JSON scene documents to MCP clients
(Claude Desktop, Cursor, VS Code, etc.) over stdio.

Design rules:
  * Every engine action goes through the real `neon` executable, invoked
    with an argument list (never a shell string).
  * Scene edits are validated with `neon scene validate --json` before the
    file is replaced, and written atomically.
  * The engine is CPU-only: nothing here claims GPU rendering.

Configuration (environment variables):
  NEON_CLI          path to the neon executable (default: auto-detect)
  NEON_PROJECT_DIR  directory that scene/asset paths are confined to
                    (default: current working directory)
"""

from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

from mcp.server.fastmcp import FastMCP

INSTRUCTIONS = (
    "Tools for the NEON CPU-only game engine. Scene and asset paths are relative to the "
    "project directory (NEON_PROJECT_DIR). Always call scene_validate or read results "
    "before assuming an edit succeeded. The engine has no GPU backend. Edits are atomic: "
    "a rejected edit leaves the file unchanged. The NEON editor reloads scenes automatically "
    "when they change on disk, so agent edits appear live in the open editor."
)

mcp = FastMCP("neon", instructions=INSTRUCTIONS)

DEFAULT_TIMEOUT = 120  # seconds


# --------------------------------------------------------------------------
# Helpers
# --------------------------------------------------------------------------
def _find_cli() -> Path:
    explicit = os.environ.get("NEON_CLI")
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit).expanduser())
    else:
        exe_name = "neon.exe" if os.name == "nt" else "neon"
        if getattr(sys, "frozen", False):  # bundled release: neon sits next to neon-mcp
            candidates.append(Path(sys.executable).resolve().parent / exe_name)
        here = Path(__file__).resolve().parents[2]  # repo root
        for root in (Path.cwd(), here):
            for preset in ("release", "dev", "debug", "relwithdebinfo"):
                candidates.append(root / "build" / preset / "neon")
    for candidate in candidates:
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return candidate.resolve()
    tried = ", ".join(str(c) for c in candidates) or "<none>"
    raise FileNotFoundError(f"neon CLI not found (set NEON_CLI). Tried: {tried}")


def _project_dir() -> Path:
    return Path(os.environ.get("NEON_PROJECT_DIR", os.getcwd())).expanduser().resolve()


def _confine(path: str) -> Path:
    """Resolve a user path and refuse anything outside the project directory."""
    root = _project_dir()
    candidate = Path(path).expanduser()
    if not candidate.is_absolute():
        candidate = root / candidate
    resolved = candidate.resolve()
    if resolved != root and root not in resolved.parents:
        raise ValueError(f"path {resolved} is outside the project directory {root}")
    return resolved


def _run(args: list[str], timeout: int = DEFAULT_TIMEOUT) -> dict[str, Any]:
    """Run `neon <args>` and return a structured result. Never raises for exit codes."""
    cli = _find_cli()
    try:
        proc = subprocess.run(
            [str(cli), *args],
            cwd=str(_project_dir()),
            capture_output=True,
            text=True,
            timeout=timeout,
            shell=False,
        )
    except subprocess.TimeoutExpired:
        return {"ok": False, "exit_code": None, "error": f"timed out after {timeout}s", "args": args}
    result: dict[str, Any] = {
        "ok": proc.returncode == 0,
        "exit_code": proc.returncode,
        "args": args,
        "stdout": proc.stdout,
        "stderr": proc.stderr,
    }
    # Parse JSON output when the command produced it.
    stripped = proc.stdout.strip()
    if stripped.startswith("{") or stripped.startswith("["):
        try:
            result["data"] = json.loads(stripped)
        except json.JSONDecodeError:
            pass
    return result


def _read_scene(path: Path) -> dict[str, Any]:
    if not path.is_file():
        raise FileNotFoundError(f"scene not found: {path}")
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or data.get("format") != "neon.scene":
        raise ValueError("not a neon.scene document")
    return data


def _write_scene_validated(path: Path, data: dict[str, Any]) -> dict[str, Any]:
    """Write `data` to a temp file, validate it with the engine, then atomically replace `path`."""
    fd, tmp_name = tempfile.mkstemp(prefix=".neon-", suffix=".scene.json", dir=str(path.parent))
    tmp = Path(tmp_name)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as handle:
            json.dump(data, handle, indent=2)
            handle.write("\n")
        validation = _run(["scene", "validate", str(tmp), "--json"])
        if not validation["ok"]:
            return {"ok": False, "error": "engine rejected the edited scene; file left unchanged", "validation": validation}
        os.replace(tmp, path)
        return {"ok": True, "path": str(path), "validation": validation}
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)


def _finite_vec(values: list[float], n: int, label: str) -> list[float]:
    if not isinstance(values, list) or len(values) != n:
        raise ValueError(f"{label} must be a list of {n} numbers")
    out = []
    for v in values:
        f = float(v)
        if not math.isfinite(f):
            raise ValueError(f"{label} contains a non-finite number")
        out.append(f)
    return out


# --------------------------------------------------------------------------
# Engine information
# --------------------------------------------------------------------------
@mcp.tool()
def engine_version() -> dict[str, Any]:
    """Return the NEON engine version reported by the CLI."""
    return _run(["--version"])


@mcp.tool()
def doctor() -> dict[str, Any]:
    """Inspect the toolchain and host (JSON). Includes GPU availability status."""
    return _run(["doctor", "--json"])


# --------------------------------------------------------------------------
# Scenes
# --------------------------------------------------------------------------
@mcp.tool()
def scene_create(name: str, path: str) -> dict[str, Any]:
    """Create a new empty NEON scene JSON file at `path` (relative to the project dir)."""
    target = _confine(path)
    if target.exists():
        return {"ok": False, "error": f"{target} already exists"}
    target.parent.mkdir(parents=True, exist_ok=True)
    return _run(["scene", "create", name, str(target), "--json"])


@mcp.tool()
def scene_validate(path: str) -> dict[str, Any]:
    """Validate a NEON scene file with the engine."""
    return _run(["scene", "validate", str(_confine(path)), "--json"])


@mcp.tool()
def scene_inspect(path: str) -> dict[str, Any]:
    """Return the scene name and every entity (handle, name, transform) as JSON."""
    scene = _read_scene(_confine(path))
    return {
        "name": scene.get("name"),
        "entity_count": len(scene.get("entities", [])),
        "entities": scene.get("entities", []),
    }


@mcp.tool()
def project_list_scenes() -> dict[str, Any]:
    """List NEON scene files (*.scene.json) inside the project directory."""
    root = _project_dir()
    scenes = sorted(
        p.relative_to(root).as_posix() for p in root.rglob("*.scene.json")
        if not any(part.startswith(".") or part in {"build", "dist", "out"} for part in p.relative_to(root).parts)
    )
    return {"project": str(root), "scenes": scenes}


@mcp.tool()
def scene_set_entity_name(path: str, handle: str, name: str) -> dict[str, Any]:
    """Rename one entity. Name must be 1-64 characters without control characters."""
    if not (1 <= len(name) <= 64) or any(ord(c) < 32 for c in name):
        return {"ok": False, "error": "name must be 1-64 printable characters"}
    target = _confine(path)
    scene = _read_scene(target)
    for entity in scene.get("entities", []):
        if str(entity.get("handle")) == str(handle):
            entity["name"] = name
            return {"entity": entity, **_write_scene_validated(target, scene)}
    return {"ok": False, "error": f"no entity with handle {handle}"}


@mcp.tool()
def scene_add_entity(
    path: str,
    name: str,
    position: list[float] | None = None,
    rotation: list[float] | None = None,
    scale: list[float] | None = None,
) -> dict[str, Any]:
    """Add an entity to a scene. position=[x,y,z], rotation=[x,y,z,w] quaternion, scale=[x,y,z]."""
    target = _confine(path)
    scene = _read_scene(target)
    numeric = [int(str(e["handle"])) for e in scene.get("entities", []) if str(e.get("handle", "")).isdigit()]
    handle = str(max(numeric, default=0) + 1)
    entity = {
        "handle": handle,
        "name": name,
        "transform": {
            "position": _finite_vec(position or [0, 0, 0], 3, "position"),
            "rotation": _finite_vec(rotation or [0, 0, 0, 1], 4, "rotation"),
            "scale": _finite_vec(scale or [1, 1, 1], 3, "scale"),
        },
    }
    scene.setdefault("entities", []).append(entity)
    return {"entity": entity, **_write_scene_validated(target, scene)}


@mcp.tool()
def scene_set_entity_transform(
    path: str,
    handle: str,
    position: list[float] | None = None,
    rotation: list[float] | None = None,
    scale: list[float] | None = None,
) -> dict[str, Any]:
    """Update any of position/rotation/scale of one entity. Omitted fields are unchanged."""
    target = _confine(path)
    scene = _read_scene(target)
    for entity in scene.get("entities", []):
        if str(entity.get("handle")) == str(handle):
            transform = entity.setdefault("transform", {})
            if position is not None:
                transform["position"] = _finite_vec(position, 3, "position")
            if rotation is not None:
                transform["rotation"] = _finite_vec(rotation, 4, "rotation")
            if scale is not None:
                transform["scale"] = _finite_vec(scale, 3, "scale")
            return {"entity": entity, **_write_scene_validated(target, scene)}
    return {"ok": False, "error": f"no entity with handle {handle}"}


@mcp.tool()
def scene_remove_entity(path: str, handle: str) -> dict[str, Any]:
    """Remove one entity by handle from a scene."""
    target = _confine(path)
    scene = _read_scene(target)
    before = len(scene.get("entities", []))
    scene["entities"] = [e for e in scene.get("entities", []) if str(e.get("handle")) != str(handle)]
    if len(scene["entities"]) == before:
        return {"ok": False, "error": f"no entity with handle {handle}"}
    return _write_scene_validated(target, scene)


# --------------------------------------------------------------------------
# Profiling, audio, AI, physics
# --------------------------------------------------------------------------
@mcp.tool()
def cpu_profile() -> dict[str, Any]:
    """Run the measured CPU profile (JSON)."""
    return _run(["profile", "--cpu", "--json"], timeout=600)


@mcp.tool()
def physics_profile() -> dict[str, Any]:
    """Run the measured physics simulation (JSON)."""
    return _run(["physics", "profile", "--json"], timeout=600)


@mcp.tool()
def audio_test(seconds: float = 0.5) -> dict[str, Any]:
    """Synthesize a spatial test WAV into the project directory. seconds must be in (0, 30]."""
    if not (0 < seconds <= 30):
        return {"ok": False, "error": "seconds must be in (0, 30]"}
    output = _confine("neon-mcp-audio.wav")
    return _run(["audio", "test", "--output", str(output), "--seconds", str(seconds), "--json"])


@mcp.tool()
def ai_test() -> dict[str, Any]:
    """Check behavior trees and A* navigation (JSON)."""
    return _run(["ai", "test", "--json"])


@mcp.tool()
def ai_profile() -> dict[str, Any]:
    """Benchmark A* queries and crowd steering (JSON)."""
    return _run(["ai", "profile", "--json"], timeout=600)


# --------------------------------------------------------------------------
# Assets
# --------------------------------------------------------------------------
@mcp.tool()
def assets_list() -> dict[str, Any]:
    """List asset manifest records."""
    return _run(["assets", "list"])


@mcp.tool()
def assets_validate(path: str = ".") -> dict[str, Any]:
    """Validate assets or an asset directory inside the project."""
    return _run(["assets", "validate", str(_confine(path))])


@mcp.tool()
def assets_import(path: str) -> dict[str, Any]:
    """Import a supported asset (and its dependencies) from inside the project."""
    return _run(["assets", "import", str(_confine(path))])


@mcp.tool()
def assets_cook(path: str) -> dict[str, Any]:
    """Cook assets into NEON containers."""
    return _run(["assets", "cook", str(_confine(path))], timeout=600)


# --------------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------------
@mcp.tool()
def run_tests() -> dict[str, Any]:
    """Run the complete Catch2 test suite (`neon test --all`). May take several minutes."""
    return _run(["test", "--all"], timeout=1800)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="NEON MCP server")
    parser.add_argument(
        "--transport",
        choices=["stdio", "streamable-http"],
        default="stdio",
        help="stdio for local agents (Claude Code/Desktop, Codex, WorkBuddy); "
             "streamable-http to serve over HTTP on --host/--port",
    )
    parser.add_argument("--host", default="127.0.0.1", help="HTTP bind address (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=8765, help="HTTP port (default: 8765)")
    args = parser.parse_args(argv)
    if args.transport == "streamable-http":
        mcp.settings.host = args.host
        mcp.settings.port = args.port
        print(f"NEON MCP listening on http://{args.host}:{args.port}/mcp", file=sys.stderr)
        mcp.run(transport="streamable-http")
    else:
        mcp.run(transport="stdio")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
