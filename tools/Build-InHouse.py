"""Build and package SwiftEdit over the GUI.Forms tapeout its pin names.

    python3 tools/Build-InHouse.py                     every target in turn
    python3 tools/Build-InHouse.py --target linux-x64  one target

The in-house build: it links the GUI.Forms SDK that template_harness's
harness/tapeout.py keeps for the commit ci/dependencies.json names,
compiles SwiftEdit's own sources alone, and packages them with this
repository's packager into dist/<target>. It builds that tapeout first
when it is missing, and fails when a toolkit source was compiled in its own
build. GitHub's workers build with their own
workflows instead. template_harness is found through
HARNESS_TAPEOUT_TOOLS (its harness/ folder), else in or beside this checkout.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import sys

ROOT: Path = Path(__file__).resolve().parents[1]


def harness_folder() -> Path:
    candidates: list[Path] = [ROOT / 'template_harness/harness', ROOT.parent / 'template_harness/harness']
    if os.environ.get('HARNESS_TAPEOUT_TOOLS'):
        candidates.insert(0, Path(os.environ['HARNESS_TAPEOUT_TOOLS']))
    folder: Path
    for folder in candidates:
        if (folder / 'tapeout_app.py').is_file():
            return folder
    raise SystemExit('No template_harness with harness/tapeout_app.py: set HARNESS_TAPEOUT_TOOLS to its harness folder')


sys.path.insert(0, str(harness_folder()))
import tapeout_app  # noqa: E402
from tapeout_app import App, Built  # noqa: E402
from publication_version import baseline  # noqa: E402


PROGRAMS: tuple[str, ...] = ('SwiftEdit', 'swiftedit-terminal', 'swiftedit-cli')


def options(built: Built) -> list[str]:
    result: list[str] = ['-DSWIFTEDIT_RELEASE_VERSION=' + built.version, '-DNOTEPAD_NATIVE_TESTS=OFF']
    return result


def package(built: Built) -> list[list[str]]:
    script: str = 'Package-Mac.py' if built.system == 'macos' else 'Package-Desktop.py'
    command: list[str] = [sys.executable, '-B', str(ROOT / 'tools' / script), '--build', str(built.build),
                          '--sdk', str(built.sdk.parent),
                          '--sdk-manifest', str(built.build / tapeout_app.SDK_RECORD_NAME), '--make-installer',
                          # The programs are started by the target's own smoke round, not by the host that packages them.
                          '--no-run']
    if built.system != 'macos':
        command += ['--platform', built.target]
    if built.system == 'linux':
        command += ['--depends', tapeout_app.package_depends(built, PROGRAMS)]
    return [command]


APP: App = App(name='swiftedit', root=ROOT, targets=('notepad', 'swiftedit-terminal', 'swiftedit-cli'),
               options=options, package=package, version=baseline, products='dist',
               environment=lambda built: {'SWIFTEDIT_RELEASE_VERSION': built.version})

if __name__ == '__main__':
    raise SystemExit(tapeout_app.main(APP))
