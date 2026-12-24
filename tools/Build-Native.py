"""Build, test and package SwiftEdit with public packages from pinned source."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from typing import BinaryIO, Protocol, TextIO
from publication_version import project_version


class Digest(Protocol):
    def update(self, data: bytes) -> None: ...
    def hexdigest(self) -> str: ...


def run(arguments: list[str]) -> None:
    print('+ ' + ' '.join(arguments), flush=True)
    subprocess.run(arguments, check=True)


def sha256(path: Path) -> str:
    digest: Digest = hashlib.sha256()
    stream: BinaryIO
    with path.open('rb') as stream:
        data: bytes = stream.read(1024 * 1024)
        while data:
            digest.update(data)
            data = stream.read(1024 * 1024)
    result: str = digest.hexdigest()
    return result


def gui_forms_toolchain() -> list[str]:
    """The pinned GUI.Forms' toolchain options for this host.

    Linux and macOS: gui_forms/cmake/llvm.cmake. Windows: x86_64-pc-windows-msvc
    on STXlib's own runtime (GUI.Forms 1.0.6; no MinGW), whose three locations
    gui_forms/tools/own_runtime.py build sets in the environment. GUI.Forms'
    tools/toolkit_configure.py chooses, so SwiftEdit configures as the SDK did.
    """
    tools: str = str(Path('gui_forms/tools').resolve())
    if tools not in sys.path:
        sys.path.insert(0, tools)
    import toolkit_configure
    options: list[str] = toolkit_configure.toolchain_options(Path('gui_forms').resolve())
    return options


# The sanitized configuration, matching GUI.Forms' sanitizer trees
# (template_harness ci_build_steps.py): AddressSanitizer and
# UndefinedBehaviorSanitizer on SwiftEdit's own code, every report fatal,
# line tables only. The installed GUI.Forms and stx_rtf2md packages
# are not instrumented; their code runs unchecked but their allocations are
# still tracked. LeakSanitizer runs where AddressSanitizer carries it (Linux
# and macOS; the MinGW runtime on Windows has none), with SwiftEdit's
# suppressions in tests/lsan.supp.
SANITIZER_FLAGS: str = ('-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer '
                        '-fdebug-compilation-dir=.')
SANITIZER_LINK_FLAGS: str = '-fsanitize=address,undefined'
SANITIZER_BUILD_TYPE_FLAGS: str = '-O2 -gline-tables-only -DNDEBUG'


def sanitizer_configuration(platform: str) -> list[str]:
    """CMake options for the sanitized tree; sets the sanitizer runtime options in this process's environment."""
    detect_leaks: str = '0' if platform.startswith('windows-') else '1'
    os.environ['ASAN_OPTIONS'] = 'detect_leaks=' + detect_leaks + ':halt_on_error=1:abort_on_error=0:print_summary=1'
    os.environ['UBSAN_OPTIONS'] = 'print_stacktrace=1:halt_on_error=1:print_summary=1'
    if detect_leaks == '1':
        os.environ['LSAN_OPTIONS'] = ('suppressions=' + str(Path('tests/lsan.supp').resolve())
                                      + ':print_suppressions=0')
    options: list[str] = ['-DCMAKE_BUILD_TYPE=RelWithDebInfo',
                          '-DCMAKE_C_FLAGS_RELWITHDEBINFO=' + SANITIZER_BUILD_TYPE_FLAGS,
                          '-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=' + SANITIZER_BUILD_TYPE_FLAGS]
    if platform == 'macos-arm64':
        # llvm.cmake keeps the pinned libc++ flags in CMAKE_<LANG>_FLAGS_INIT,
        # which a command-line CMAKE_<LANG>_FLAGS would replace; the
        # environment joins them instead, at a tree's first configure.
        options.append('-DCMAKE_OBJCXX_FLAGS_RELWITHDEBINFO=' + SANITIZER_BUILD_TYPE_FLAGS)
        os.environ['CFLAGS'] = SANITIZER_FLAGS
        os.environ['CXXFLAGS'] = SANITIZER_FLAGS
        os.environ['OBJCXXFLAGS'] = SANITIZER_FLAGS
        os.environ['LDFLAGS'] = SANITIZER_LINK_FLAGS
    else:
        options.extend(['-DCMAKE_C_FLAGS=' + SANITIZER_FLAGS, '-DCMAKE_CXX_FLAGS=' + SANITIZER_FLAGS,
                        '-DCMAKE_EXE_LINKER_FLAGS=' + SANITIZER_LINK_FLAGS,
                        '-DCMAKE_SHARED_LINKER_FLAGS=' + SANITIZER_LINK_FLAGS])
    return options


def main() -> None:
    parser: argparse.ArgumentParser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--platform', choices=['macos-arm64', 'windows-x64', 'windows-arm64', 'linux-x64', 'linux-arm64'],
                        required=True)
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--installers', action='store_true')
    phase: argparse._MutuallyExclusiveGroup = parser.add_mutually_exclusive_group()
    phase.add_argument('--build-only', action='store_true')
    phase.add_argument('--test-package-only', action='store_true')
    phase.add_argument('--package-only', action='store_true',
                       help='package an already built tree without ctest or the benchmarks')
    parser.add_argument('--sanitize', action='store_true',
                        help='build and test SwiftEdit under AddressSanitizer and UndefinedBehaviorSanitizer')
    arguments: argparse.Namespace = parser.parse_args()
    if arguments.jobs < 1:
        parser.error('--jobs must be positive')
    if arguments.platform.startswith('windows-'):
        # The Windows target for GUI.Forms' toolkit_configure.py and toolchain file (x64 or arm64).
        os.environ['HARNESS_WINDOWS_ARCH'] = arguments.platform.removeprefix('windows-')
    if arguments.sanitize and (arguments.installers or arguments.test_package_only or arguments.package_only):
        parser.error('a sanitized build is tested, never packaged')
    # SWIFTEDIT_LOCKSTEP (local builds only; tools/prepare_dependencies.py)
    # builds against the machine's lockstep GUI.Forms in trees of its own. It
    # turns the native window tests off and never packages.
    lockstep: bool = bool(os.environ.get('SWIFTEDIT_LOCKSTEP', ''))
    tree: str = ('app-lockstep' if lockstep else 'app') + ('-sanitize' if arguments.sanitize else '')
    # macOS built on the Linux build host and packaged on a Mac (owner ruling,
    # 2026-12-23): both work through the fixed root, the link to the workspace
    # on both machines, so the tree's recorded paths hold on the Mac.
    # GUI_FORMS_MACOS_TARGET (gui_forms' macos-cross action) marks the build
    # host; SWIFTEDIT_FIXED_ROOT the Mac. The Mac only tests and packages.
    cross: bool = bool(os.environ.get('GUI_FORMS_MACOS_TARGET')) and sys.platform.startswith('linux')
    workspace: Path = (Path('/tmp/macos-nuc/src') if cross or os.environ.get('SWIFTEDIT_FIXED_ROOT')
                       else Path('.').resolve())
    if cross and not arguments.build_only:
        parser.error('macOS on the build host is built only; the Mac tests and packages it')
    build: Path = workspace / ('.build/native-' + arguments.platform + '/' + tree)
    sdk: Path = build.parent / ('sdk-lockstep' if lockstep else 'sdk')
    manifest: dict = json.loads((sdk / 'manifest.json').read_text(encoding='utf-8'))
    dependencies: dict = json.loads(Path('ci/dependencies.json').read_text())
    gui: Path
    toolchain: list[str]
    prefix: str
    if lockstep:
        if (manifest.get('dependency_mode') != 'lockstep-installed-prefix'
                or manifest['platform'] != arguments.platform):
            raise RuntimeError('The lockstep packages differ from the dependency lock; run prepare_dependencies.py')
        gui = Path(manifest['gui_forms_prefix'])
        toolchain = ['-DCMAKE_TOOLCHAIN_FILE=' + manifest['toolchain_file']]
        os.environ['CCACHE_DIR'] = manifest['ccache_dir']
        if manifest['llvm_runtime']:
            os.environ['GUI_FORMS_LLVM_RUNTIME'] = manifest['llvm_runtime']
        # The lockstep prefix carries stx_rtf2md beside GUI.Forms.
        prefix = str(gui)
    else:
        if (manifest['provider_revision'] != dependencies['revision']
                or manifest.get('stx_rtf2md_revision') != dependencies['revision']
                or manifest['platform'] != arguments.platform):
            raise RuntimeError('Installed packages differ from the dependency lock')
        gui = sdk / 'gui-forms-sdk'
        # Only a configure reads the toolchain (the Mac that tests and packages
        # has no GUI.Forms checkout).
        toolchain = [] if (arguments.test_package_only or arguments.package_only) else gui_forms_toolchain()
        if cross:
            toolchain.append('-DGUI_FORMS_HOST_TOOLS_DIR=' + os.environ['GUI_FORMS_HOST_TOOLS_DIR'])
        os.environ['CCACHE_DIR'] = str(Path('.ccache').resolve())
        if arguments.platform == 'macos-arm64':
            os.environ['GUI_FORMS_LLVM_RUNTIME'] = str(workspace / '.build/toolchain/llvm-23.1.7-macos14')
        # The SDK prefix carries the stx packages beside GUI.Forms.
        prefix = str(gui)
    lock: dict = {'provider_revision': manifest['provider_revision']}
    os.environ['PATH'] = str(gui / 'bin') + os.pathsep + os.environ['PATH']
    os.environ['CCACHE_BASEDIR'] = str(Path('.').resolve())
    os.environ['CCACHE_COMPILERCHECK'] = 'content'
    native_tests: bool = not lockstep and not arguments.sanitize
    configuration: list[str] = ['-DCMAKE_BUILD_TYPE=Release']
    if arguments.sanitize:
        configuration = sanitizer_configuration(arguments.platform)
    if not (arguments.test_package_only or arguments.package_only):
        run(['cmake', '-S', str(workspace), '-B', str(build), '-G', 'Ninja'] + configuration + [
             '-DSWIFTEDIT_RELEASE_VERSION=' + project_version(),
             '-DCMAKE_PREFIX_PATH=' + prefix, '-DNOTEPAD_NATIVE_TESTS=' + ('ON' if native_tests else 'OFF'),
             *toolchain,
             '-DCMAKE_C_COMPILER_LAUNCHER=ccache', '-DCMAKE_CXX_COMPILER_LAUNCHER=ccache',
             '-DCMAKE_OBJCXX_COMPILER_LAUNCHER=ccache'])
        run(['cmake', '--build', str(build), '--parallel', str(arguments.jobs)])
    if arguments.build_only:
        return
    if arguments.package_only:
        if lockstep:
            raise RuntimeError('A lockstep build is never packaged')
        package_build(arguments, build, sdk)
        return
    run(['ctest', '--test-dir', str(build), '--output-on-failure', '--timeout', '60'])
    if arguments.sanitize:
        print('Sanitized build tested. Evidence and packages come only from the release build.', flush=True)
        return
    if lockstep:
        print('Lockstep build tested. Evidence and packages come only from pinned builds.', flush=True)
        return
    benchmark: Path = build / ('swiftedit-terminal-end-bench.exe' if os.name == 'nt'
                               else 'swiftedit-terminal-end-bench')
    evidence: Path = build / 'terminal-end-evidence'
    evidence.mkdir(exist_ok=True)
    summary: TextIO
    with (evidence / 'summary.txt').open('w', encoding='utf-8') as summary:
        measured: subprocess.CompletedProcess[bytes] = subprocess.run(
            [str(benchmark), str(evidence / 'fixtures')], check=False, timeout=120,
            stdout=summary, stderr=subprocess.STDOUT)
    measured.check_returncode()
    revision_output: str = subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True)
    revision: str = revision_output.strip()
    receipt: dict[str, object] = {
        'source_revision': revision,
        'provider_revision': lock['provider_revision'], 'platform': arguments.platform,
        'executable_sha256': sha256(benchmark), 'status': 'completed',
        'scope': 'headless read-only terminal end scan; not native input-to-screen latency',
        'fixture_bytes': 16777216, 'viewport': [80, 24], 'trials_per_fixture': 8,
        'source_budgets': [8192, 65536], 'trials_per_budget': 4,
        'budget_order': [8192, 65536, 65536, 8192, 8192, 65536, 65536, 8192],
        'percentiles': 'nearest rank; per-step samples pooled across trials',
        'clock_overhead': 'included; step wall intervals include process CPU clock calls',
        'cpu_clock': 'GetProcessTimes on Windows, std::clock on POSIX; process-wide; resolution varies',
        'cache_state': 'not controlled; trials run sequentially',
        'performance_threshold': 'none'}
    (evidence / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    search_benchmark: Path = build / ('swiftedit-search-bench.exe' if os.name == 'nt'
                                      else 'swiftedit-search-bench')
    search_evidence: Path = build / 'search-evidence'
    search_evidence.mkdir(exist_ok=True)
    with (search_evidence / 'summary.txt').open('w', encoding='utf-8') as summary:
        measured = subprocess.run(
            [str(search_benchmark), str(search_evidence / 'fixtures')], check=False,
            timeout=120, stdout=summary, stderr=subprocess.STDOUT)
    measured.check_returncode()
    search_receipt: dict[str, object] = {
        'source_revision': revision, 'provider_revision': lock['provider_revision'],
        'platform': arguments.platform, 'executable_sha256': sha256(search_benchmark),
        'status': 'completed',
        'scope': 'headless SessionSearch steps; not native input-to-screen or idle CPU',
        'fixture_bytes': 16777216, 'trials_per_mode': 3,
        'modes': ['literal Z', 'one-grapheme wildcard followed by literal Z'],
        'comparison_work_budget': 4096, 'ordinary_source_context': 8192,
        'percentiles': 'nearest rank; per-step samples pooled across trials',
        'clock_overhead': 'included; step wall intervals include process CPU clock calls',
        'cpu_clock': 'GetProcessTimes on Windows, std::clock on POSIX; process-wide; resolution varies',
        'cache_state': 'not controlled; literal then wildcard, sequential trials',
        'performance_threshold': 'none',
        'limits': 'three simple-pattern fixtures; not exhaustive query-complexity coverage'}
    (search_evidence / 'receipt.json').write_text(json.dumps(search_receipt, indent=2) + '\n', encoding='utf-8')
    copy_benchmark: Path = build / ('swiftedit-text-copy-bench.exe' if os.name == 'nt'
                                    else 'swiftedit-text-copy-bench')
    copy_evidence: Path = build / 'text-copy-evidence'
    copy_evidence.mkdir(exist_ok=True)
    copy_receipt: dict[str, object] = {
        'source_revision': revision, 'provider_revision': lock['provider_revision'],
        'platform': arguments.platform, 'executable_sha256': sha256(copy_benchmark),
        'status': 'started',
        'scope': 'headless SessionTextCopy stages; not physical input latency or idle CPU',
        'fixture_bytes': 16777216, 'trials_per_fixture': 3, 'source_step_bytes': 65536,
        'fixtures': ['ASCII', 'Unicode', 'invalid UTF-8'],
        'operations': ['prepare', 'step', 'dispatch', 'publication total', 'completion', 'cancel'],
        'validation': 'every completed output compared byte-for-byte with whole-source conversion; cancelled destination absent; source stamp unchanged',
        'percentiles': 'nearest rank; steps pooled across trials; other phases only three samples per fixture',
        'clock': 'steady_clock wall; GetProcessTimes Windows or std::clock POSIX process CPU',
        'cpu_fields': 'measured for step/publication total; empty elsewhere; coarse accounting may report zero',
        'cache_state': 'uncontrolled; ASCII then Unicode then invalid; validation after each trial',
        'completion_wait_ms': 8, 'process_timeout_seconds': 120,
        'performance_threshold': 'none'}
    try:
        with (copy_evidence / 'summary.txt').open('w', encoding='utf-8') as summary:
            measured = subprocess.run(
                [str(copy_benchmark), str(copy_evidence / 'fixtures')], check=False,
                timeout=120, stdout=summary, stderr=subprocess.STDOUT)
        copy_receipt['exit_code'] = measured.returncode
        copy_receipt['status'] = 'completed' if measured.returncode == 0 else 'failed'
        measured.check_returncode()
    except subprocess.TimeoutExpired:
        copy_receipt['status'] = 'timed_out'
        raise
    finally:
        (copy_evidence / 'receipt.json').write_text(json.dumps(copy_receipt, indent=2) + '\n', encoding='utf-8')
    navigation_benchmark: Path = build / ('swiftedit-terminal-navigation-bench.exe' if os.name == 'nt'
                                          else 'swiftedit-terminal-navigation-bench')
    navigation_evidence: Path = build / 'navigation-evidence'
    navigation_evidence.mkdir(exist_ok=True)
    navigation_receipt: dict[str, object] = {
        'source_revision': revision, 'provider_revision': lock['provider_revision'],
        'platform': arguments.platform, 'executable_sha256': sha256(navigation_benchmark),
        'status': 'started', 'trials_per_fixture': 5, 'viewport': [80, 24],
        'repeated_moves_each_direction': 1000, 'maximum_moves_per_slice': 16,
        'scope': 'headless shared-loop navigation to screen-string submission; excludes OS input delivery and physical presentation',
        'clock': 'steady_clock wall time; sample-vector insertion excluded',
        'percentiles': 'nearest rank, pooled slices across trials and both directions',
        'cache_state': 'uncontrolled; sequential ASCII, Unicode, control/invalid-byte fixtures',
        'performance_threshold': 'none'}
    try:
        with (navigation_evidence / 'summary.txt').open('w', encoding='utf-8') as summary:
            measured = subprocess.run(
                [str(navigation_benchmark), str(navigation_evidence / 'fixtures')],
                check=False, timeout=120, stdout=summary, stderr=subprocess.STDOUT)
        navigation_receipt['exit_code'] = measured.returncode
        navigation_receipt['status'] = 'completed' if measured.returncode == 0 else 'failed'
        measured.check_returncode()
    except subprocess.TimeoutExpired:
        navigation_receipt['status'] = 'timed_out'
        raise
    finally:
        (navigation_evidence / 'receipt.json').write_text(json.dumps(navigation_receipt, indent=2) + '\n', encoding='utf-8')
    package_build(arguments, build, sdk)


def package_build(arguments: argparse.Namespace, build: Path, sdk: Path) -> None:
    package: list[str] = [sys.executable, '-B', 'tools/Package-Mac.py', '--build', str(build), '--sdk', str(sdk)]
    if arguments.platform != 'macos-arm64':
        package = [sys.executable, '-B', 'tools/Package-Desktop.py', '--build', str(build),
                   '--sdk', str(sdk), '--platform', arguments.platform]
    if arguments.installers:
        package.append('--installer')
    run(package)


if __name__ == '__main__':
    main()
