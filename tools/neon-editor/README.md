# NEON Editor (optional desktop shell)

This directory contains a separate PySide6 desktop application. It is not a
runtime dependency of `neon_engine` or the headless `neon` CLI.

```bash
python3 -m venv .venv-editor
. .venv-editor/bin/activate
python -m pip install -r tools/neon-editor/requirements.txt
cmake --preset release
cmake --build --preset release --target neon
python tools/neon-editor/main.py --cli build/release/neon --project .
```

The editor provides:

- a **3D viewport** (CPU software renderer): orbit (drag), pan (right-drag),
  zoom (wheel), select (click), move on the ground (drag entity), height
  (Shift+drag), add (double-click ground), focus (F), frame all (Home);
- a **Top 2D** tab for an overhead view;
- a scene inspector, a properties panel (name, position, quaternion rotation, scale);
- undo/redo, Save with engine validation, and live reload when an AI agent edits the file;
- asynchronous CLI output and CPU, audio, AI, and test commands.

GPU rendering is unavailable; the 3D view is software-rendered.

Standalone builds: `python tools/package_editor.py --neon-cli build/release/neon --target linux-x64`.
Connecting AI agents: see [docs/AGENTS.md](../../docs/AGENTS.md).

See [docs/EDITOR.md](../../docs/EDITOR.md) for testing and release limitations.
