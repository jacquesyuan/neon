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

The desktop shell is a CPU workspace and scene inspector. It does not provide a
3D viewport, GPU telemetry, audio playback, animation, or a scripting runtime.
Save Scene Copy writes the current NEON JSON document and validates it through
the CLI. Audio Test writes a real WAV file but does not open an audio device.

Release archives include the editor source, its pinned requirements, and this
documentation so it can be launched in a Python environment. They do not claim
to contain a standalone native editor executable. The optional GUI integration
test is run by the GitHub Actions editor job on Ubuntu with the offscreen Qt
platform.
