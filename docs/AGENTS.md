# Connecting AI agents to NEON (MCP)

`neon-mcp` is a Model Context Protocol server. It gives an AI agent tools to create
scenes, add and move entities, validate edits, run profiles, and run the test suite,
all through the real `neon` engine CLI. Edits are atomic: the engine validates a new
scene before it replaces the file, so a bad edit never corrupts your scene.

The open NEON editor reloads a scene when an agent changes it on disk, so you can watch
an agent's edits appear in the 3D view.

## 1. Know your two paths

| Setting | Meaning |
| --- | --- |
| `NEON_PROJECT_DIR` | Folder the agent may read and write. Paths outside it are rejected. |
| `NEON_CLI` | Optional. Path to the `neon` engine executable. Bundled releases find it automatically when it sits next to `neon-mcp`. |

Use the same project folder in the editor (`File > Open`) and in the agent config, so
the editor shows what the agent writes.

## 2. Pick an executable

- **Release bundle:** `neon-mcp` (Linux) or `neon-mcp.exe` (Windows), next to `neon`.
- **From source:** `python tools/neon-mcp/server.py` with `pip install -r tools/neon-mcp/requirements.txt`.

Examples below use `/abs/path/neon-mcp`. On Windows use `C:\\path\\to\\neon-mcp.exe`.

## 3. Claude Code

```bash
claude mcp add neon \
  -e NEON_PROJECT_DIR=/abs/path/to/project \
  -e NEON_CLI=/abs/path/to/neon \
  -- /abs/path/neon-mcp
claude mcp list        # neon should show as connected
```

## 4. Claude Desktop

Edit `claude_desktop_config.json` (Settings > Developer > Edit Config), then restart:

```json
{
  "mcpServers": {
    "neon": {
      "command": "/abs/path/neon-mcp",
      "env": {
        "NEON_PROJECT_DIR": "/abs/path/to/project",
        "NEON_CLI": "/abs/path/to/neon"
      }
    }
  }
}
```

## 5. OpenAI Codex (CLI, IDE extension and desktop app share this config)

Add it from the command line:

```bash
codex mcp add neon --env NEON_PROJECT_DIR=/abs/path/to/project \
  --env NEON_CLI=/abs/path/to/neon -- /abs/path/neon-mcp
codex mcp list
```

Or write `~/.codex/config.toml` by hand (on Windows, `%USERPROFILE%\.codex\config.toml`):

```toml
[mcp_servers.neon]
command = "C:\\path\\to\\neon-mcp.exe"   # use forward slashes on Linux/macOS
tool_timeout_sec = 300                  # test runs and profiles can be slow

[mcp_servers.neon.env]
NEON_PROJECT_DIR = "C:\\path\\to\\project"
NEON_CLI = "C:\\path\\to\\neon.exe"
```

Type `/mcp` in Codex to confirm the server is connected.

## 6. WorkBuddy (desktop app)

WorkBuddy custom connectors are configured in the desktop app, not the web app.

1. Open **Experts · Skills · Connectors**, switch to **Connectors**, and click **Custom connectors**.
2. Click **Add MCP** and paste:

```json
{
  "mcpServers": {
    "neon": {
      "type": "stdio",
      "command": "/abs/path/neon-mcp",
      "env": {
        "NEON_PROJECT_DIR": "/abs/path/to/project",
        "NEON_CLI": "/abs/path/to/neon"
      }
    }
  }
}
```

3. Save, then click **Trust** on the new entry. WorkBuddy does not connect to custom
   servers until you trust them. A green dot means the tools loaded.

The same entry can also be placed in `~/.workbuddy/mcp.json` (no leading dot in the
file name). WorkBuddy's docs say it reads one server per `mcpServers` block, so if you
already have another custom connector, check that it still loads after you add NEON.

## 7. Agents that connect by URL (HTTP)

Start the server yourself:

```bash
neon-mcp --transport streamable-http --host 127.0.0.1 --port 8765
```

Point any client that supports Streamable HTTP at `http://127.0.0.1:8765/mcp`. Example
Codex entry:

```toml
[mcp_servers.neon_http]
url = "http://127.0.0.1:8765/mcp"
```

Security: the HTTP server has no login. It binds to `127.0.0.1` by default, so only
programs on your machine can reach it. Do not bind it to `0.0.0.0` or put it behind a
public tunnel unless you add authentication in front of it.

## 8. What the agent can do

| Area | Tools |
| --- | --- |
| Engine | `engine_version`, `doctor` |
| Scenes | `project_list_scenes`, `scene_create`, `scene_validate`, `scene_inspect` |
| Entities | `scene_add_entity`, `scene_set_entity_transform`, `scene_set_entity_name`, `scene_remove_entity` |
| Measure | `cpu_profile`, `physics_profile`, `ai_test`, `ai_profile`, `audio_test` |
| Assets | `assets_list`, `assets_validate`, `assets_import`, `assets_cook` |
| Quality | `run_tests` (`neon test --all`) |

## 9. Limits to know

- The engine is CPU-only. The 3D view is a software renderer, and agents cannot see the
  screen. They work from scene data and validation results.
- Tools return the CLI's JSON output, and the agent should read `ok`/`errors` before
  it assumes an edit worked.
- Tools that run the engine (profiles, tests) can take minutes. The MCP timeouts above
  are set for that.
