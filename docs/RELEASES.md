# GitHub builds and releases

`.github/workflows/build-and-release.yml` provides two paths through the same
build:

- Pushes to branches and pull requests configure the `release` CMake preset with
  warnings as errors, build on Ubuntu and Windows, and run CTest.
- Pushes of tags beginning with `v` run the same builds and then publish the
  downloaded binary archives to a GitHub release.

## Tag convention

| Tag | GitHub release |
| --- | --- |
| `v0.2.0` | Stable release, marked as latest |
| `v0.2.0-rc.1` | Pre-release |
| `v0.2.0-beta.2` | Pre-release |

Any tag containing `-` after the `v` prefix is treated as a pre-release. Use a
tag that points to a commit containing the workflow. Creating a tag is a
maintainer operation; the workflow does not create or push tags itself.

## Published files

Each platform job packages the headless `neon` CLI and `EngineValidation` sample
with `LICENSE`, `README.md`, documentation, and the optional editor source and
pinned Python requirements. The separate editor workflow
(`.github/workflows/editor-release.yml`) builds standalone `neon-editor`,
`neon-mcp`, and `neon` executables for Windows x64 and Linux x64, bundled with
`README.txt`, `docs/AGENTS.md`, and the license. Those bundles are workflow
artifacts; attach them to a release manually or extend the release job.
Linux is distributed as `.tar.gz`; Windows is distributed as `.zip`. The release
job uploads both archives and uses `--clobber` when rerunning an existing
release workflow, so assets can be refreshed without duplicating them. A separate
Ubuntu editor job runs the PySide6 offscreen integration test before release.

The workflow uses the GitHub-provided `GITHUB_TOKEN` with `contents: write`
only in the release job. It does not use a personal access token.

To package a local build manually:

```bash
bash scripts/package-release.sh build/release dist linux-x64
# Or, after a multi-config Windows build:
bash scripts/package-release.sh build/release dist windows-x64
```

GPU rendering and audio-device playback are not included in these CPU release
archives.
