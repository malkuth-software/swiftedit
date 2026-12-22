"""The published GUI.Forms SDK must be authenticated, and stay inside its prefix, before it replaces a source build."""
import hashlib
import io
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from prepare_dependencies import SDK_CONFIG, import_sdk, sdk_members

CONFIG: str = SDK_CONFIG.as_posix()


def write_archive(path: Path, entries: list[tuple[str, int, str]]) -> str:
    with tarfile.open(path, 'w:gz') as bundle:
        name: str
        kind: int
        link: str
        for name, kind, link in entries:
            member: tarfile.TarInfo = tarfile.TarInfo(name)
            member.type = kind
            member.linkname = link
            data: bytes = b'x' if kind == tarfile.REGTYPE else b''
            member.size = len(data)
            bundle.addfile(member, io.BytesIO(data) if data else None)
    return hashlib.sha256(path.read_bytes()).hexdigest()


class SdkAdmission(unittest.TestCase):
    def test_valid_import(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root: Path = Path(temporary)
            archive: Path = root / 'sdk.tar.gz'
            expected: str = write_archive(archive, [(CONFIG, tarfile.REGTYPE, ''),
                                                    ('gui-forms-sdk/lib/libgui.a', tarfile.REGTYPE, '')])
            import_sdk(archive, root / 'sdk', expected)
            self.assertTrue((root / 'sdk' / CONFIG).is_file())

    def test_digest_mismatch_changes_nothing(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root: Path = Path(temporary)
            archive: Path = root / 'sdk.tar.gz'
            write_archive(archive, [(CONFIG, tarfile.REGTYPE, '')])
            with self.assertRaises(ValueError):
                import_sdk(archive, root / 'sdk', '0' * 64)
            self.assertFalse((root / 'sdk').exists())

    def test_rejects_entries_outside_the_prefix(self) -> None:
        bad: tuple[str, int, str]
        for bad in [('outside', tarfile.REGTYPE, ''), ('gui-forms-sdk/../outside', tarfile.REGTYPE, ''),
                    ('/abs', tarfile.REGTYPE, ''), ('gui-forms-sdk/dev', tarfile.CHRTYPE, ''),
                    ('gui-forms-sdk/hard', tarfile.LNKTYPE, 'gui-forms-sdk/lib'),
                    ('gui-forms-sdk/up', tarfile.SYMTYPE, '../../etc'), ('gui-forms-sdk/abs', tarfile.SYMTYPE, '/etc')]:
            with self.subTest(name=bad[0]), tempfile.TemporaryDirectory() as temporary:
                archive: Path = Path(temporary) / 'sdk.tar.gz'
                write_archive(archive, [(CONFIG, tarfile.REGTYPE, ''), bad])
                with tarfile.open(archive, 'r:gz') as bundle, self.assertRaises(ValueError):
                    sdk_members(bundle)

    def test_rejects_an_archive_without_the_package_config(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            archive: Path = Path(temporary) / 'sdk.tar.gz'
            write_archive(archive, [('gui-forms-sdk/lib/libgui.a', tarfile.REGTYPE, '')])
            with tarfile.open(archive, 'r:gz') as bundle, self.assertRaises(ValueError):
                sdk_members(bundle)


if __name__ == '__main__':
    unittest.main()
