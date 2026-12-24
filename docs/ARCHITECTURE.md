# NEON Engine architecture

NEON is organized as a reusable engine library (`neon_engine`), a CLI executable
(`neon`), a Catch2 test executable (`neon_tests`), and a small CPU validation
sample (`EngineValidation`). There is no mandatory graphical editor or GUI
runtime dependency.

## Implemented module boundaries

| Module | Responsibility | CLI surface |
| --- | --- | --- |
| `engine/core` | Types, assertions, logging, configuration, math, platform files/time/process queries | `neon doctor` |
| `engine/memory` | System, fixed-block pool, stack, and linear allocators with balanced accounting | reported by diagnostics APIs |
| `engine/ecs` | Generation-checked entities, sparse-set component stores, views, and update systems | used by the validation sample |
| `engine/jobs` | Worker pool, futures, parallel loops, and dependency-aware task scheduling | exercised by `neon profile --cpu` |
| `engine/events` | Typed synchronous subscriptions with safe unsubscription | library API |
| `engine/resources` | Typed file resource loading, caching, metadata, reload, and handle lifetime | library API |
| `engine/serialization` | Strict JSON and little-endian binary serialization | JSON CLI reports |
| `engine/profiling` | Scoped CPU timings, process snapshots, JSON and CSV export | `neon profile --cpu` |
| `engine/physics` | Sphere/plane dynamics, sweep-and-prune broadphase, impulses, raycasts, constraints, plane CCD, telemetry | `neon physics profile` |
| `engine/scene` | Named ECS scenes, JSON save/load, validation, and scene management | `neon scene create`, `neon scene validate` |
| `engine/assets` | OBJ/glTF/GLB/image/WAV/font/scene inspection, import, cooked containers, and manifests | `neon assets import`, `validate`, `cook`, `list` |
| `engine/audio` | Procedural CPU synthesis, stereo spatial mixing, buses, occlusion, reverb, telemetry, and WAV export | `neon audio test`, `neon audio profile` |
| `engine/ai` | Typed-blackboard behavior trees, grid A*, and crowd separation/steering with walkability checks | `neon ai test`, `neon ai profile` |
| `tools/neon-cli` | Headless command dispatcher, interactive terminal dashboard, and test-runner integration | `neon dashboard`, `neon --help` |
| `tools/neon-editor` | Optional PySide6 desktop scene inspector and asynchronous CLI controller | `python tools/neon-editor/main.py` |

Views are synchronous and do not permit structural component changes during
iteration. Event publication is synchronous; payloads are borrowed for the
duration of the callback. Resource handles use shared ownership so cache
unloading does not invalidate live users. Behavior trees are reactive and retain
no per-node running memory between ticks. Crowd steering supplies separation and
axis-separated, swept grid walkability checks; it does not claim physical
agent-agent collision resolution or navmesh path following.

## Current non-goals and explicit seams

There is no GPU rendering backend, audio device backend, animation system,
networking stack, or scripting runtime in this checkpoint. AI is limited to
reusable behavior trees, grid A*, and local crowd steering; it does not include
navmesh generation, learned agents, or advanced decision making. The physics
module is a sphere/plane foundation; angular dynamics, arbitrary shapes, and
sphere-sphere CCD are not yet implemented. Asset cooking supports OBJ, glTF/GLB,
PNG/JPEG/HDR, WAV, NEON scene JSON, and basic font metadata; it does not yet
implement texture compression or the remaining format-specific importers. Those
are roadmap items, not silently simulated features. The profiler reports GPU
availability as unavailable, and the validation sample prints the same limitation.
Audio is likewise a CPU synthesis/mixing foundation: it does not open a playback
device or claim compressed-format streaming/environmental acoustic support. The
optional desktop editor is a CPU scene inspector with real CLI integration; it
does not provide a 3D viewport or GPU telemetry and is distributed as source.

The intended extension points are independent engine modules behind the same
library/CLI boundaries. New backends must provide real calculations or device
interactions and tests; status output alone is not considered an implementation.
