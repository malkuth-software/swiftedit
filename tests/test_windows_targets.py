"""windows-arm64 beside windows-x64 (owner, 2026-12-05): installers named by their platform."""
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

TOOLS: Path = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(TOOLS))
import installers  # noqa: E402


class WindowsTargetTests(unittest.TestCase):
    def test_either_windows_platform_builds_the_windows_installer_under_its_name(self) -> None:
        calls: list[tuple[str, str]] = []

        def windows(bundle: Path, output: Path, scratch: Path, platform: str = 'windows-x64') -> tuple[Path, str]:
            installer: Path = output / ('SwiftEdit-1.0.0-' + platform + '-setup.exe')
            installer.write_bytes(b'MZ')
            calls.append((platform, installer.name))
            return installer, 'checked'

        with tempfile.TemporaryDirectory() as directory:
            output: Path = Path(directory) / 'dist'
            output.mkdir()
            with mock.patch.dict(os.environ, {'GITHUB_ACTIONS': 'true'}), \
                    mock.patch.object(installers, 'windows', side_effect=windows), \
                    mock.patch.object(installers, 'project_version', return_value='1.0.0'):
                for platform in ('windows-x64', 'windows-arm64'):
                    result: dict[str, str] = installers.build_and_verify(Path(directory), output, platform)
                    self.assertEqual(result['filename'], 'SwiftEdit-1.0.0-' + platform + '-setup.exe')
        self.assertEqual([platform for platform, _ in calls], ['windows-x64', 'windows-arm64'])


if __name__ == '__main__':
    unittest.main()
