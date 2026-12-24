#!/usr/bin/env python3
"""Launch the optional NEON editor shell."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

try:
    from PySide6.QtCore import QTimer
    from PySide6.QtWidgets import QApplication

    from editor import EditorWindow, find_cli
except ImportError as error:
    print(
        "Could not load the optional desktop editor dependencies (PySide6 or Qt "
        "system libraries). Install tools/neon-editor/requirements.txt in a "
        f"virtual environment and install the Qt runtime libraries. Details: {error}",
        file=sys.stderr,
    )
    raise SystemExit(2) from error


def main() -> int:
    parser = argparse.ArgumentParser(description="NEON editor-style CPU workspace")
    parser.add_argument("--cli", help="Path to the neon executable")
    parser.add_argument("--project", help="Project/content directory (default: current directory)")
    parser.add_argument("--smoke-test", action="store_true", help="Open briefly and exit for offscreen smoke tests")
    args = parser.parse_args()
    project_dir = Path(args.project).expanduser().resolve() if args.project else Path.cwd()
    try:
        cli_path = find_cli(args.cli, project_dir)
    except FileNotFoundError as error:
        parser.error(str(error))

    app = QApplication(sys.argv)
    app.setApplicationName("NEON Editor")
    app.setOrganizationName("NEON")
    window = EditorWindow(cli_path, project_dir)
    window.show()
    window.refresh_engine_status()
    if args.smoke_test:
        QTimer.singleShot(500, app.quit)
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
