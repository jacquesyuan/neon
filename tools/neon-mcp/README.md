# NEON MCP server

Exposes the NEON engine to MCP clients (Claude Desktop, Cursor, VS Code, ...)
over stdio. Every action runs the real `neon` CLI with an argument list (no shell),
and scene edits are validated by the engine before the file is replaced.

The engine is CPU-only; these tools never claim GPU rendering.

## Setup

    python3 -m venv .venv && . .venv/bin/activate
    pip install -r tools/neon-mcp/requirements.txt
    cmake --preset dev && cmake --build build/dev --target neon

## Run

    NEON_CLI=/path/to/build/dev/neon NEON_PROJECT_DIR=/path/to/project \
      python tools/neon-mcp/server.py                       # stdio (default)
    python tools/neon-mcp/server.py --transport streamable-http --port 8765

Standalone: `neon-mcp` / `neon-mcp.exe` in the editor bundle (see docs/AGENTS.md).
Step-by-step setup for Claude Code, Claude Desktop, Codex, and WorkBuddy:
[docs/AGENTS.md](../../docs/AGENTS.md).

Example client config (`mcpServers`):

    {"neon": {"command": "python", "args": ["/abs/path/tools/neon-mcp/server.py"],
              "env": {"NEON_CLI": "/abs/path/build/dev/neon", "NEON_PROJECT_DIR": "/abs/path/project"}}}

## Tools

| Tool | Purpose |
| --- | --- |
| engine_version, doctor | Version and host/toolchain info |
| scene_create, scene_validate, scene_inspect | Scene lifecycle |
| scene_add_entity, scene_set_entity_transform, scene_remove_entity | Validated scene edits (atomic write) |
| cpu_profile, physics_profile, ai_test, ai_profile | Measured profiles and checks (JSON) |
| audio_test | Writes a test WAV into the project |
| assets_list, assets_validate, assets_import, assets_cook | Asset pipeline |
| project_list_scenes, scene_set_entity_name | Discovery and rename |
| run_tests | `neon test --all` |

File paths are confined to `NEON_PROJECT_DIR`; paths escaping it are rejected.

## Tests

    cd tools/neon-mcp && NEON_TEST_CLI=/path/to/neon python -m unittest test_server -v
