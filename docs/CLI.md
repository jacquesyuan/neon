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
- `test` locates the `neon_tests` executable beside `neon` and runs the complete
  Catch2 suite. `--all` is accepted as an explicit request for that same complete
  suite. Build with `NEON_BUILD_TESTS=ON` first.

Planned project, asset, scene, general simulation, renderer, and audio commands
will be added only with working implementations and documented exit behavior.
