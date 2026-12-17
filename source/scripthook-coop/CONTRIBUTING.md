# Contributing to 4PlayersCoop

Use [GitHub Issues](https://github.com/vyksav/4PlayersCoop/issues) for technical support, bug reports and feature proposals. Follow the [reporting checklist](README.md#support-and-bug-reports). Keep new feature proposals separate from release fixes.

## Repository Layout

- `probe/story_probe.cpp` — Main ScriptHook VI co-op plugin (clone lifecycle, input handling, auto-aim, weapons/pickups, dynamic camera bridge, overhead badges).
- `probe/coop_menu.h` — Co-op overlay menu structure, pages, and custom renderer.
- `probe/coop_input_bridge.h` / `probe/coop_input_bridge.cpp` — Shared input routing bridge between the plugin and `larp-coop.exe`.
- `probe/build/coop_regression.cpp` & `probe/build/bridge_regression.cpp` — Offline regression test suite.
- `scripts/launch-coop.ps1` & `Play-Coop.cmd` — English plug-and-play launcher.
- `runtime/shvi/` contains only the default configuration and NativeDB table.

## Building and testing v1.1.0

Use a fresh VS 2022 x64 Developer PowerShell with MSVC v143, MASM, Windows SDK 10.0.22621.0 and DXC, CMake/CTest, Git, Python 3.11+ and Rust 1.98.1 via rustup. Follow [BUILD.md](BUILD.md#toolchain-and-dependencies) for the complete toolchain and pinned dependencies. The [historical v1.0.0 reconstruction](BUILD.md#choose-the-source) has different patches and is only for historical review.

From the checkout root, choose a new work directory. This command builds the current working files, runs the co-op, bridge, core, trainer and overlay checks, and generates validation ZIPs.

~~~powershell
$work = Join-Path $PWD 'probe/build/pr-check'
python -B scripts/package-release.py --work $work
if ($LASTEXITCODE) { throw 'Validation failed' }
~~~

Use the [CTest commands](BUILD.md#re-run-existing-regressions) to rerun tests on an existing build. Rebuild changed code before testing it. For documentation-only changes, check links, menu names and package inventories. Add new shared guides to `COMMON` in `scripts/bundles.py` so both ZIPs include them.

## Distribution

Maintainers generate the [Windows and Corresponding Source pair](BUILD.md#generate-the-release-pair) from a reviewed clean commit. Keep all three compiled components together and distribute them through [GitHub Releases](https://github.com/vyksav/4PlayersCoop/releases) alongside their matching prepared source, inventories, provenance and checksums. The records document source-to-binary correspondence for that build. They do not guarantee byte-identical independent rebuilds.

## Pull Request Guidelines

- Keep all code, comments, UI text, and docs in **English**.
- Never commit game assets, saves (`profile/`), build artifacts (`*.obj`, `*.pdb`), or logs (`*.log`).
- Describe the change, checks performed and any untested scenarios. Distinguish in-game observations from offline checks and user reports.
- Update the [controls guide](CONTROLS.md) and [changelog](CHANGELOG.md) when behavior changes. Preserve the [license](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
