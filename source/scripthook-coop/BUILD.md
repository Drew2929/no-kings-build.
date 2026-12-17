# Building 4PlayersCoop v1.1.0 for Windows x64

For installation, use the compiled Windows ZIP from [GitHub Releases](https://github.com/vyksav/4PlayersCoop/releases) and the [player guide](README.md). This document covers the stable LARP 1.2.4 build. The experimental AMD host has a separate build process.

## Choose the source

- **Historical v1.0.0 reconstruction.** Use the [original release](https://github.com/vyksav/4PlayersCoop/releases/tag/v1.0.0) and [archived reconstruction instructions](https://github.com/vyksav/4PlayersCoop/blob/a7847741c5223e8bee294b6802af879291815183/BUILD.md). The historical host patch and camera-only core belong to that reconstruction. It does not establish a byte-identical rebuild or serve as v1.1.0 Corresponding Source.
- **Current checkout.** Start with the validation workflow below. It prepares dependencies, compiles, runs tests and creates a local validation pair.
- **Matching v1.1.0 Corresponding Source ZIP.** Follow the [offline rebuild](#rebuild-the-corresponding-source-without-network-access). This archive already includes prepared sources and dependencies.

## Toolchain and dependencies

Use a fresh x64 Developer PowerShell for VS 2022 with MSVC v143, MASM, Windows SDK 10.0.22621.0 (including DXC), CMake 3.24+, Git, Python 3.11+ and rustup with Rust 1.98.1 x86_64-pc-windows-msvc. Tested toolset 14.42.34433, compiler 19.42.34435 and CMake 3.29.5. Use a stock toolchain environment without custom compiler wrappers or flags. No game installation is needed.

Ensure MSBuild, CTest, the SDK resource compiler and the x64 compiler and assembler are on PATH. The build script locates DXC in the selected Windows SDK. The six pinned trees are LarpCity, ScriptHook VI, MinHook, Dear ImGui, Zycore and Zydis. Preparation patches LARP, ScriptHook VI and MinHook. The host uses Cargo.lock and the plugin and core share the patched SDK. See [third-party notices](THIRD_PARTY_NOTICES.md) for credits and licenses.

## Validate a checkout

From the checkout root choose a **new** directory on a local drive. The process temporarily assigns a free drive letter to shorten paths. Keep the work directory outside the checkout or under ignored probe/build/.

~~~powershell
$work = Join-Path $PWD 'probe/build/validation'
python -B scripts/package-release.py --work $work
if ($LASTEXITCODE) { throw 'Validation failed' }
Get-Content "$work/dist/SHA256SUMS.txt"
~~~

Default runs use the working files on top of HEAD and always label both ZIPs validation. For offline builds add --cache PATH pointing to six NAME-upstream.zip archives and set CARGO_HOME to a populated Cargo cache. Otherwise GitHub and crates.io are needed during preparation. scripts/upstream.json records repository, full revision and archive SHA-256 per tree. Changed archive bytes fail closed. Review upstream changes and the aggregate dependency hash in scripts/stage.py together before updating either.

The pipeline checks the three patches in reverse after application, validates SDK ABI 1.8 and locks all prepared dependencies by path and content. Cargo vendors the locked crates and compiles frozen with a fresh home and target. CMake builds the DLL and ASI against the same patched SDK with disconnected FetchContent. Only the new x64 Release outputs can enter packaging. Do not commit EXE, DLL or ASI files. Historical files belong to their original release only. Preserve the exact Cargo sources including platform import libraries, upstream test data and license files. The Windows package excludes build inputs, samples, local profiles and generated caches.

## Rebuild the corresponding source without network access

Extract the entire source ZIP to a new directory. From its root verify its manifest, map an unused drive (example Z) and run the same build and tests. Keep .cargo/config.toml and source/vendor intact.

~~~powershell
Get-Content SHA256SUMS.txt | ForEach-Object {
    if ($_ -notmatch '^([0-9a-f]{64})  (.+)$') { throw 'Invalid manifest' }
    if ((Get-FileHash -LiteralPath $Matches[2] -Algorithm SHA256).Hash -ne $Matches[1]) { throw $_ }
}
subst.exe Z: $PWD.Path
if ($LASTEXITCODE) { throw 'Choose a free drive' }
try {
    python -B Z:/scripts/build.py
    if ($LASTEXITCODE) { throw 'Build failed' }
} finally { subst.exe Z: /d }
$work = $PWD.Path
~~~

Outputs under the work directory are rust/x86_64-pc-windows-msvc/release/larp.exe (packaged as bin/larp-coop.exe), core/Release/shvi_core.dll and plugin/Release/story_probe.asi.

## Re-run existing regressions

From a completed build use the work path above. CTest runs the built executables. Remap the original drive letter for absolute paths in CMake's generated test files (see core/CMakeCache.txt).

~~~powershell
$drive = (Select-String -Path "$work/core/CMakeCache.txt" -Pattern '^CMAKE_HOME_DIRECTORY:INTERNAL=([A-Za-z]:)/').Matches[0].Groups[1].Value
subst.exe $drive $work
if ($LASTEXITCODE) { throw 'Original drive unavailable' }
try {
    ctest --test-dir "$drive/plugin" -C Release -R '^coop_regression$' --no-tests=error --output-on-failure
    if ($LASTEXITCODE) { throw 'Co-op or input bridge failed' }
    ctest --test-dir "$drive/core" -C Release -R '^(shvi_tests|trainer_logic|overlay_warp_.*)$' --no-tests=error --output-on-failure
    if ($LASTEXITCODE) { throw 'Core, trainer or WARP failed' }
} finally { subst.exe $drive /d }
~~~

The co-op executable includes bridge_regression.cpp. Each build checks all 13 CTest cases including ten WARP cases. See core/results.xml and plugin/results.xml in the work directory.

## Generate the release pair

For maintainers only, after review and integration. In a clean checkout, compare the full HEAD SHA with the approved revision before running the final command. Use a new work directory.

~~~powershell
$commit = git rev-parse HEAD
python -B scripts/package-release.py --work probe/build/final --final-commit $commit
if ($LASTEXITCODE) { throw 'Packaging failed' }
~~~

Final mode requires a clean HEAD strictly descended from the freeze base and reads files from Git objects. Inspect both `*.inventory.txt` files in `probe/build/final/dist/`. Both archives include the player and contributor guides, changelog, launcher, configuration, NativeDB, license texts and notices.

| Archive | Additional contents |
| --- | --- |
| `4PlayersCoop-v1.1.0-Windows-x64.zip` | The freshly built host, core and plugin |
| `4PlayersCoop-v1.1.0-Corresponding-Source.zip` | Prepared source trees, patches, SDK, vendored Cargo dependencies, build and packaging scripts, tests and input hashes |

## Verify correspondence and distribute

Each ZIP contains `SHA256SUMS.txt` for all other entries and the same `PROVENANCE.json`. The source ZIP's `BUILD-INPUTS.sha256` lists staged sources checked before and after compilation. The SHA-256 of the path-to-digest dictionary serialized by Python's `json.dumps` with `sort_keys=True` is recorded as `buildInputsSHA256`. Provenance also identifies the commit, source archive and three binary hashes. The outer manifest covers the pair, inventories and provenance.

These unsigned records associate one set of inputs with the outputs of that build. Bit-for-bit reproducibility would require independent rebuilds producing identical bytes and has not been established. Distribute compiled binaries through [GitHub Releases](https://github.com/vyksav/4PlayersCoop/releases). Keep them out of Git.

For network distribution under GPLv3 section 6(d), provide the exact Corresponding-Source ZIP at the same location and at no extra charge for as long as the binaries are offered. Link it prominently beside the Windows download and provide the outer manifest, inventories and provenance. Automatic repository archives omit prepared dependencies. Keep [license and attribution notices](THIRD_PARTY_NOTICES.md) intact. Packaging performs no publication.
