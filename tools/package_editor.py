#!/usr/bin/env python3
"""Build standalone NEON editor + MCP executables and bundle them with the engine CLI.

Output (per target):
  dist/neon-editor-<target>/
      neon-editor(.exe)   desktop editor (PySide6, 3D viewport, inspector)
      neon-mcp(.exe)      MCP server for Claude, Codex, WorkBuddy and other agents
      neon(.exe)          the engine CLI the other two drive
      README.txt, LICENSE, docs/
  dist/neon-editor-<target>.zip (windows) or .tar.gz (linux)

The archive contains executables and documentation only. No source code.

Usage:
  python tools/package_editor.py --neon-cli build/release/neon --target linux-x64
  python tools/package_editor.py --neon-cli build/release/Release/neon.exe --target windows-x64

Requires PyInstaller plus tools/neon-editor/requirements.txt and tools/neon-mcp/requirements.txt
in the same Python environment. PyInstaller cannot cross-compile: run this on the target OS
(the GitHub Actions workflow .github/workflows/editor-release.yml does this for Windows and Linux).
"""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EDITOR_DIR = ROOT / "tools" / "neon-editor"
MCP_DIR = ROOT / "tools" / "neon-mcp"


def run(cmd: list[str]) -> None:
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True)


def pyinstaller(name: str, entry: Path, extra_paths: list[Path], windowed: bool, work: Path) -> Path:
    cmd = [
        sys.executable, "-m", "PyInstaller",
        "--noconfirm", "--clean", "--onefile",
        "--name", name,
        "--distpath", str(work / "bin"),
        "--workpath", str(work / "pyi-build"),
        "--specpath", str(work / "pyi-spec"),
    ]
    for path in extra_paths:
        cmd += ["--paths", str(path)]
    if windowed and sys.platform == "win32":
        cmd.append("--windowed")  # GUI app: no console window
    cmd.append(str(entry))
    run(cmd)
    exe = "%s.exe" % name if sys.platform == "win32" else name
    return work / "bin" / exe


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--neon-cli", required=True, type=Path, help="path to the built neon executable")
    parser.add_argument("--target", required=True, help="e.g. linux-x64 or windows-x64")
    parser.add_argument("--out", type=Path, default=ROOT / "dist", help="output directory")
    parser.add_argument("--extra", type=Path, action="append", default=[],
                        help="extra built executable to include (repeatable), e.g. EngineValidation")
    args = parser.parse_args()

    if not args.target.startswith(("linux-", "windows-")):
        parser.error("--target must start with linux- or windows-")
    if sys.platform.startswith("win") != args.target.startswith("windows-"):
        parser.error(f"target {args.target} must be built on that OS (PyInstaller cannot cross-compile)")
    cli = args.neon_cli.resolve()
    if not cli.is_file():
        parser.error(f"neon CLI not found: {cli}")

    out = args.out.resolve()
    work = out / "_work"
    bundle = out / f"neon-editor-{args.target}"
    shutil.rmtree(work, ignore_errors=True)
    shutil.rmtree(bundle, ignore_errors=True)
    bundle.mkdir(parents=True)

    editor_exe = pyinstaller("neon-editor", EDITOR_DIR / "main.py", [EDITOR_DIR], True, work)
    mcp_exe = pyinstaller("neon-mcp", MCP_DIR / "server.py", [MCP_DIR], False, work)

    for built in (editor_exe, mcp_exe):
        shutil.copy2(built, bundle / built.name)
    neon_name = cli.name
    shutil.copy2(cli, bundle / neon_name)
    for extra in args.extra:
        if not extra.resolve().is_file():
            parser.error(f"extra executable not found: {extra}")
        shutil.copy2(extra, bundle / extra.name)
    for doc in ("LICENSE", "README.md"):
        if (ROOT / doc).exists():
            shutil.copy2(ROOT / doc, bundle / doc)
    shutil.copytree(ROOT / "docs", bundle / "docs", dirs_exist_ok=True)
    shutil.copy2(ROOT / "tools" / "bundle" / "README.txt", bundle / "README.txt")

    if args.target.startswith("linux-"):
        for exe in [p for p in bundle.iterdir() if p.suffix == "" and p.name.startswith(("neon", "Engine"))]:
            exe.chmod(0o755)
        archive = out / f"{bundle.name}.tar.gz"
        with tarfile.open(archive, "w:gz") as tar:
            tar.add(bundle, arcname=bundle.name)
    else:
        archive = out / f"{bundle.name}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as zf:
            for path in sorted(bundle.rglob("*")):
                zf.write(path, path.relative_to(out))

    shutil.rmtree(work, ignore_errors=True)
    print(f"bundle: {bundle}")
    print(f"archive: {archive}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
