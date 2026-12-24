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

Each platform job (Windows x64 and Linux x64) builds the engine with the
release preset, runs the C++ and editor/MCP tests, then packages one archive:

- `neon-editor-windows-x64.zip` or `neon-editor-linux-x64.tar.gz`

Each archive contains executables and documentation only, with no source code:
`neon-editor` (`neon-editor.exe` on Windows), `neon-mcp` (`neon-mcp.exe`),
`neon` (`neon.exe`), `EngineValidation`, `docs/`, `README.txt`, `README.md`, and
`LICENSE`. The packaging script is `tools/package_editor.py`, which runs PyInstaller
on the platform it is run on. Each packaged executable is smoke-tested before upload.

The release job uploads the archives with `--clobber`, so a rerun of the same tag
refreshes assets without duplicating them.
