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

The editor provides a content browser, scene/entity inspector, engine status,
and asynchronous CLI output. It can create and validate scenes and run CPU,
audio, AI, and test commands. The scene area is deliberately an inspector, not
a simulated 3D viewport: GPU rendering is unavailable.

See [docs/EDITOR.md](../../docs/EDITOR.md) for testing and release limitations.
