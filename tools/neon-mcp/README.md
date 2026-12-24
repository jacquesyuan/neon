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
| scene_create, scene_open, scene_current | Create a new scene and open it, open an existing scene, or query the open scene |
| scene_validate, scene_inspect | Validate or inspect a scene file |
| scene_add_entity, scene_set_entity_transform, scene_remove_entity | Validated scene edits (atomic write, open scene only) |
| cpu_profile, physics_profile, ai_test, ai_profile | Measured profiles and checks (JSON) |
| audio_test | Writes a test WAV into the project |
| assets_list, assets_validate, assets_import, assets_cook | Asset pipeline (accepts `.glb`) |
| project_list_scenes, scene_set_entity_name | Discovery and rename |

File paths are confined to `NEON_PROJECT_DIR`; paths escaping it are rejected.

## Scene-first order (required)

Entity tools only edit the scene that is currently **open in this server session**:

1. Call `scene_create(name, path)` (new file; refuses to overwrite an existing file) **or**
   `scene_open(path)` (existing file, validated by the engine first) and check `ok == True`.
2. Call `scene_add_entity`, `scene_set_entity_transform`, `scene_set_entity_name`, or
   `scene_remove_entity` with the same `path`.
3. To switch to a different scene, call `scene_open` for it first. `scene_current()` returns
   `{ok, open, open_scene}`.

If no scene is open, or `path` is not the open scene, entity tools return
`{"ok": false, "error": "...", "open_scene": ...}` **without creating, overwriting, or raising
uncaught `FileNotFoundError` exceptions**. `scene_create` or `scene_open` returning `ok=False`
never marks a file open. The open NEON editor reloads changes to the open scene from disk.

## stdio framing and `input_value='\n'` errors

In stdio mode the server wraps `sys.stdin.buffer` in a line filter that drops blank and
whitespace-only lines before the Python MCP SDK parses JSON-RPC. Bare newlines (`\n`, `\r\n`)
otherwise fail `JSONRPCMessage.model_validate_json` (`EOF while parsing a value`,
`input_value='\n'`) and make the MCP server emit `Received exception from stream` plus repeated
`Internal Server Error` `notifications/message` frames. With the filter, pressing Enter in a
terminal or newline keepalives on stdin are ignored. Standard MCP stdio framing is still required:
one complete JSON-RPC message per line, and nothing except JSON-RPC on stdout.

If `NEON_CLI` is not set, `server.py` auto-detects `build/<preset>/neon` as well as multi-config
builds such as `build/dev/RelWithDebInfo/neon.exe`. Setting `NEON_CLI` explicitly is still recommended.

## Tests

    cd tools/neon-mcp && NEON_TEST_CLI=/path/to/neon python -m unittest test_server -v
