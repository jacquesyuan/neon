NEON Engine - Editor and AI-agent bundle
=========================================

Contents
  neon-editor(.exe)  Desktop editor: 3D viewport, 2D top view, inspector,
                     properties, undo/redo, save, live reload.
  neon-mcp(.exe)     MCP server that lets AI agents drive the engine and edit scenes.
  neon(.exe)         Engine CLI used by both programs. Keep it in the same folder.

Start the editor
  Windows:  double-click neon-editor.exe   (or run it from a terminal)
  Linux:    ./neon-editor                  (mark executable first: chmod +x neon-editor)
  Open a scene with File > Open, or create one with New.

Connect an AI agent (MCP)
  The MCP server speaks stdio by default. Point the agent at the executable and set
  NEON_PROJECT_DIR to the folder that holds your scenes. See docs/AGENTS.md for exact
  steps for Claude Code, Claude Desktop, OpenAI Codex and WorkBuddy.

  Quick check from a terminal:
      neon-mcp --help

  Over HTTP (for agents that connect by URL):
      neon-mcp --transport streamable-http --port 8765

Limitations
  The engine is CPU-only. The 3D view is a software renderer (boxes with lighting), not
  a GPU renderer. Agents cannot access your screen; they edit the same scene files the
  editor shows, and the editor reloads them.
