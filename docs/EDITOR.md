# Editor and terminal dashboard

## Native terminal dashboard

Run `neon dashboard` for the interactive C++ dashboard. It provides scene
creation/loading/saving, entity creation, validation, asset/audio/AI/CPU
commands, command history, and `quit`. Use quoted paths when they contain
spaces. `neon dashboard --json` prints a non-interactive snapshot for scripts
and CI.

## Optional desktop shell

The desktop shell in `tools/neon-editor` uses PySide6 Essentials and launches
the real `neon` executable with `QProcess`; it does not emulate engine results.
Install its optional dependency in a virtual environment:

```bash
python3 -m venv .venv-editor
. .venv-editor/bin/activate
python -m pip install -r tools/neon-editor/requirements.txt
cmake --preset release
cmake --build --preset release --target neon
python tools/neon-editor/main.py --cli build/release/neon --project .
```

Use `--smoke-test` to open and close the window automatically. For a headless
CI test, use:

```bash
QT_QPA_PLATFORM=offscreen \
NEON_TEST_CLI="$PWD/build/release/neon" \
python -m unittest discover -s tools/neon-editor -p 'test_*.py' -v
```

The integration test executes the real CLI, creates a scene, validates it, and
checks the editor's scene/entity inspector. A display server or an offscreen
Qt platform is required; minimal Linux systems may also need `libgl1`, `libegl1`,
and `libxkbcommon0`. The C++ engine tests do not require PySide6.

## Scope and packaging

The desktop editor is a CPU workspace with a software 3D viewport. The 3D view
draws each entity as a transformed, flat-shaded box, with orbit, pan, zoom,
select, drag-to-move (ground plane, or Shift for height), add by double-click,
and focus. A 2D top view is available as a second tab. The editor has undo/redo,
Save with validation, and live reload when an external tool such as an AI agent
changes the open scene. It does not provide GPU rendering, GPU telemetry, audio
playback, animation, or a scripting runtime.
Save Scene Copy writes the current NEON JSON document and validates it through
the CLI. Audio Test writes a real WAV file but does not open an audio device.

Standalone bundles are produced by `tools/package_editor.py` (PyInstaller, one
executable per program). They contain `neon-editor` (`.exe` on Windows, `./neon-editor`
on Linux), `neon-mcp`, and `neon`, plus `README.txt` and the docs. The editor
GitHub Actions workflow builds and smoke-tests each platform. The GUI tests run
headless with the offscreen Qt platform. Build locally with:

    python tools/package_editor.py --neon-cli build/release/neon --target linux-x64
