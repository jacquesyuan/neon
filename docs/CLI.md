# CLI reference

All commands are headless and return nonzero on invalid usage or failure.

```text
neon --version
neon doctor
neon doctor --json
neon profile --cpu
neon profile --cpu --json
neon profile --cpu --csv
neon physics profile
neon physics profile --json
neon scene create CityTest ./CityTest.scene.json
neon scene validate ./CityTest.scene.json --json
neon assets validate ./tests/data --json
neon assets import ./tests/data --output ./imported
neon assets cook ./tests/data --output ./cooked --manifest ./assets.manifest.json
neon assets list --manifest ./assets.manifest.json --json
neon audio test --output ./audio-test.wav --seconds 1
neon audio profile --json
neon ai test --json
neon ai profile --json
neon dashboard
neon dashboard --json
neon test
neon test --all
neon --help
```

- `doctor` reports the actual compiler, CMake version, OS, logical CPU count,
  load, process memory, working directory, logger level, and tracked allocator
  bytes. `--json` emits a machine-readable document.
- `profile --cpu` runs real ECS and worker-pool workloads while recording scoped
  timings. It prints a terminal table, CSV, or JSON. GPU status is explicitly
  unavailable because no GPU backend is configured.
- `physics profile` runs a real 64-sphere/plane simulation for 120 steps and
  reports frame time, active bodies, contact pairs, broadphase/narrowphase work,
  solver passes, CCD checks/hits, penetration, memory, and CPU profile data.
  `--json` emits the telemetry and profile as one machine-readable document.
- `scene create <name> [path]` writes a real JSON scene with a root entity.
  The default path is `<name>.scene.json`; existing files require `--force`.
  `--json` reports the created path and entity count.
- `scene validate [path]` loads and validates a scene, reporting duplicate or
  missing names/transforms and non-finite values. The default path is
  `scene.json`; `--json` provides a machine-readable validation result.
- `assets validate [path]` validates a file or recursively validates a directory.
  The default path is `assets`. Supported files are OBJ, glTF/GLB, PNG/JPEG/HDR,
  WAV, NEON scene JSON, and TrueType/OpenType metadata. Unsupported files in a
  directory are reported as skipped; malformed supported files are errors.
  `--json` emits processed assets, skips, and errors.
- `assets import <path> [--output dir]` copies supported files and their local
  dependencies into an import tree. The default output is `imported`; existing
  manifests are loaded and updated. Dependencies must remain inside the source
  file's directory so relative references remain valid.
- `assets cook <path> [--output dir] [--manifest path]` writes versioned
  `.neonasset` containers. OBJ payloads are packed with deduplicated vertices and
  triangle indices; other supported payloads retain their source bytes. The
  default output is `cooked`, and the default manifest is
  `assets.manifest.json` in the project root.
- `assets list [--manifest path] [--json]` lists manifest records without
  modifying them.
- `audio test [--output path] [--seconds seconds] [--json]` synthesizes a real
  spatial stereo buffer and writes 16-bit PCM WAV. The default output is
  `neon_audio_test.wav`; duration must be in `(0, 30]` seconds. JSON includes
  measured RMS, peak, clipping, mix time, and telemetry. No audio device is opened.
- `audio profile [--json]` benchmarks 32 procedural sources across 120 stereo
  buffers and reports measured mix time, frames, RMS/peak, clipping, and CPU
  profile data. It also does not open an audio device.
- `ai test [--json]` executes a real behavior-tree sequence and an A* query around
  blocked cells. It reports the behavior status, action count, path length, and
  expanded-node count; a failed check returns nonzero.
- `ai profile [--json]` benchmarks 32 A* queries on an obstacle grid and 60 crowd
  steering steps for 16 agents. JSON includes path/expansion telemetry, crowd
  collision-avoidance counts, and measured CPU profile data. This is CPU AI
  foundation profiling, not a learned-agent or navmesh benchmark.
- `dashboard [--json]` opens the interactive C++ editor-style terminal. It
  supports scene new/load/save/validate/entity commands, asset/audio/AI/CPU
  commands, `run <command>`, full history, and `quit`. `--json` prints a
  non-interactive scene/capability snapshot instead of starting the input loop.
- `test` locates the `neon_tests` executable beside `neon` and runs the complete
  Catch2 suite. `--all` is accepted as an explicit request for that same complete
  suite. Build with `NEON_BUILD_TESTS=ON` first.

The optional desktop editor is launched with `python tools/neon-editor/main.py`;
see `docs/EDITOR.md`. Planned project, remaining asset formats, general
simulation, renderer, audio-device, and advanced-AI commands
will be added only with working implementations and documented exit behavior.
