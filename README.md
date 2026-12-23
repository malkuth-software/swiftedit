# SwiftEdit

A native C++20 text editor built with the installed GUI.Forms package, using its
own Open and Save dialogs. Traditional dropdown menus, owned dialogs, plain-text
clipboard, no ribbon, browser runtime or persistent recovery files.

**Downloads:** [SwiftEdit releases](https://github.com/falseywinchnet/swiftedit/releases).
Choose a versioned cross-platform release and download the installer for your
platform. These are public downloads; GitHub sign-in is not required.

| Platform | Installer | Installation |
|---|---|---|
| Apple silicon, macOS 14+ (CI tests macOS 15) | `SwiftEdit-*-macos-arm64.pkg` | Installs `SwiftEdit.app` into Applications |
| Windows x64 | `SwiftEdit-*-windows-x64-setup.exe` | Per-user installation, Start menu shortcut and uninstall entry |
| Linux x64, Ubuntu 24.04-compatible runtime, X11 | `SwiftEdit-*-linux-amd64.deb` | Install with `sudo apt install ./SwiftEdit-*-linux-amd64.deb`; launch from the desktop menu or `swiftedit` |
| Linux arm64, Ubuntu 24.04-compatible runtime, X11 | `SwiftEdit-*-linux-arm64.deb` | Install with `sudo apt install ./SwiftEdit-*-linux-arm64.deb`; launch from the desktop menu or `swiftedit` |

Portable ZIPs and Linux tarballs remain available. Extract the entire archive
before launching the application. Releases through v0.3.10 contain portable archives only.

The installers name Malkuth Software as their vendor. The Linux package is
still `swiftedit`, and install locations, the Windows uninstall entry and Start
menu folder are unchanged, so earlier installations upgrade in place.

Mac builds are ad-hoc signed and not notarized; Windows builds are unsigned.
Each release includes SHA-256 checksums and source/SDK manifests. The terminal
editor is included on all three platforms. Builds after v0.3.0 also include the
command-session CLI on Mac at `SwiftEdit.app/Contents/MacOS/swiftedit-cli`;
v0.3.0 includes the CLI on Windows and Linux only.

Native CI builds and tests Windows x64, macOS ARM64, Linux x64 and Linux arm64 on code pushes.
It builds matching public packages from the standalone source revisions in
`ci/dependencies.json`, importing verified provider compiler caches. After all three native jobs and packaged startup checks
and installer checks pass, main pushes automatically publish one immutable
release containing all three installers and portable archives. Following
PlaySuite, the version is selected before building: baseline major/minor plus
baseline patch + workflow run number. Numbers can skip; reruns keep their version.
Pull requests and ordinary manual runs build and test without publishing.
Manual runs can request publication from main; explicit version tags remain
supported. Documentation-only pushes are skipped. Historical downloads remain available.
The
[first release evidence](docs/DOGFOOD_2026-10-01.md) records the exact checks.

This development checkpoint adds the SwiftEdit identity, separate as-opened
restore, last-save undo boundary, grapheme character/selection counts, explicit
LF/CRLF conversion, date/time insertion (F5), bracket-based filename suggestions,
and confirmation before pasting more than 500,000 bytes.

`swiftedit-cli.exe` provides a separate explicit command session with byte-faithful
editing, exact-context preview/commit, stale revision guards, bounded file pages,
read-only mode at 16 MiB, invalid-byte save refusal and Save Text Copy. CSV
commands preserve unaffected source spelling and offer strict exact arithmetic.
See [command protocol](docs/COMMAND_PROTOCOL.md) for commands and examples.

Opening an `.rtf` file imports it: GUI.Forms' stx_rtf2md library converts it to
Markdown in its dialect (attribute spans such as `[text]{u color=#c00000}` for
what Markdown lacks) and SwiftEdit opens the result as a new untitled document,
with a summary of anything not kept. SwiftEdit never writes RTF. The command
session's `rtf-to-markdown` does the same into a new file.

The GUI and command model are not yet unified. The GUI still uses the public
TextBox's 1 MiB / 4096-byte-line bounds and supports UTF-8 plus BOM-marked UTF-16.
The command model preserves raw bytes and only publishes valid UTF-8. Native
Markdown/CSV views, the conventional full-screen terminal and remaining provider
features are tracked in [the objective ledger](docs/SWIFTEDIT_OBJECTIVES.md).
This is not a claim that the full expanded product is finished.

## Build and run

SwiftEdit follows the standalone GUI.Forms / PlaySuite LLVM 23 build contract.
The exact GUI.Forms revision and published compiler-cache hashes are recorded
in `ci/dependencies.json`.

Install LLVM 23.1.x, CMake 3.25+, Ninja, ccache, Python 3.12+, Git and GitHub CLI.
Windows uses LLVM's own 23.1.7 windows-msvc release archive (the tools
template_harness pins in `harness/windows_toolchain.json`); put its `bin` directory on PATH. macOS uses
Homebrew `llvm@23`, with the provider's verified LLVM runtime for macOS 14.
Linux uses LLVM 23 and the X11/ATK dependencies listed in the native workflow.

```sh
python -B tools/prepare_dependencies.py --platform windows-x64 --restore-cache
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

Use `linux-x64`, `linux-arm64` or `macos-arm64` for the other hosts. Preparation checks out the
pinned GUI.Forms, authenticates its published cache, and builds its SDK with
its own `tools/build_sdk.py` (the stx packages, stx_rtf2md among them, install
into the same prefix) with the same toolchain.
Cache misses compile from pinned source. Integrity failures stop the import.
The source directory layout matches the provider's cache contract. Provider
sources stay in ignored directories; SwiftEdit links their exported CMake targets.

On a machine with a shared GUI.Forms lockstep build, set `SWIFTEDIT_LOCKSTEP`
to its record (for example `D:/malkuth/cache/lockstep/current-windows-x64.json`).
`prepare_dependencies.py` then only records the record's installed prefix,
and `tools/Build-Native.py --platform windows-x64` builds and
tests SwiftEdit in `.build/native-<platform>/app-lockstep`, without native
window tests and without packaging; packages come only from pinned builds.
`harness.lock` pins template_harness and must equal the GUI.Forms pin's
`gui_forms/harness.lock`.
The `cli` test runs `tests/cli_tests.ps1` with the first of `pwsh` or
`powershell` on PATH. Windows PowerShell's default execution policy refuses
the script, so put PowerShell 7 (`pwsh`) on PATH for local runs, as CI does.

`tools/Build-Native.py --platform <platform> --sanitize` builds SwiftEdit's own
code with AddressSanitizer and UndefinedBehaviorSanitizer (LeakSanitizer too on
Linux and macOS, with `tests/lsan.supp`) in `app-sanitize` (or
`app-lockstep-sanitize`) and runs the headless tests; every report fails the
run. Each native CI job runs it after packaging. The installed GUI.Forms
and stx_rtf2md packages are not instrumented.

`python3 tools/Build-InHouse.py` builds and packages SwiftEdit for every target in turn, and `--target <target>` for one; a target that fails is named and the others go on, and the command then fails. It takes the GUI.Forms SDK for `ci/dependencies.json` from the build host's tapeouts and, when it is missing, builds it first, which compiles only what changed since the kept build (template_harness `docs/tapeout-setup.md` sets the host up). The application's own build fails if a GUI.Forms, stx or STXlib source was compiled. The packages go to `dist/<target>`, with `tapeout.json` naming what they were made from. Targets are `linux-x64`, `linux-arm64`, `macos-arm64` and `windows-x64`. For macOS the output is one `*.macos-input.tar.gz` for each application, not yet signed: template_harness's `harness/macos_release.py send` puts it on the draft release, and the workflow `macos-package.yml` signs it and makes the packages with Apple's tools. It starts no program and installs nothing; the package's manifest says so.

It needs a template_harness checkout that has `harness/tapeout_app.py` (in or beside this checkout, or named by `HARNESS_TAPEOUT_TOOLS`) and this host's tapeout configuration; template_harness's `docs/adopting.md`, "One tapeout for every application", describes both. GitHub's workers use their own workflows.

`cmake --build --preset windows-x64 --target swiftedit-app` builds the GUI,
terminal and CLI. `swiftedit-check` builds the test executables and runs CTest.
`swiftedit-package` creates the platform archive and performs packaged startup
checks; run it on a dedicated runner or during coordinated desktop validation.
Native window tests are opt-in locally (`-DNOTEPAD_NATIVE_TESTS=ON`) and enabled
on dedicated CI runners. Defaults use two local compiler jobs.

`tools/Build-Windows.ps1` is the Windows build/test/stage convenience command.
It discovers Clang on PATH (or accepts `-Toolchain` / `SWIFTEDIT_TOOLCHAIN`),
prepares dependencies, incrementally builds, tests, and stages `dist/SwiftEdit`.
It checks SDK fingerprints around validation without deleting usable objects.
Use `-NativeTests` for coordinated self-closing native tests; `-BuildDirectory`
and `-StageDirectory` remain available. Running copies are protected.

CI saves compiler objects immediately after a successful build, before testing
and packaging. Renderer output is cached separately. All three platforms must
pass before automatic release publication. CI's `Build-Native.py --installers`
also checks installation, installed payload hashes and GUI/CLI startup; Windows
checks reinstall and document-preserving uninstall, and Linux checks package removal.
Installer installation tests run only on dedicated GitHub Actions runners.
The packaging tools retain their
runtime-closure checks, native launch checks, checksums and source manifests.

Launch `dist/SwiftEdit/SwiftEdit.exe`, optionally with one quoted Unicode path.
Run `dist/SwiftEdit/swiftedit-cli.exe` with stdin/stdout pipes for command sessions.

## Ownership and boundaries

This is an independent repository at `C:/Users/Shadow/notepad`; the source
directory and historical internal C++ namespace have not been renamed.
GUI.Forms owns native editing mechanics and the host Open and Save As dialogs;
SwiftEdit owns interpretation, session behavior and publication. See
[known gaps](docs/KNOWN_GAPS.md) and [validation](docs/VALIDATION.md).

## MacBook and cross-platform builds

Native GUI and terminal builds, tests and packaging run on Windows, macOS and
Linux in [the native workflow](.github/workflows/native-builds.yml). Download
applications from Releases; CI diagnostic artifacts contain additional test and
performance evidence. Older Mac-only releases remain available.

The expanded feature set is not complete. The owner reports that blank-window
Mac CPU usage appears resolved in dogfooding; GUI polish remains in progress. See the
[objective ledger](docs/SWIFTEDIT_OBJECTIVES.md) for remaining work.
