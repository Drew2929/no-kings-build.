@echo off
setlocal EnableExtensions
title GTA VI - build VI:MP from source (server, test bots, client, ViceHook)
rem Made 2026-12-15. Sources (copied here by Claude, no prebuilt programs):
rem   work\modbuild\vimp\VI-MP     VI-MP/VI-MP commit 0182157 (0.3.2, GPL-3.0-or-later)
rem   work\modbuild\vimp\vicehook  ACDevkit/vicehook commit a204bbbc (MIT) + VI-MP's third_party\vicehook-patches
rem Builds: libopus source fetch (checked by SHA-256, the project's own script), vimp-server.exe, vimp-bot.exe,
rem vimp.exe (cargo), ViceHook.dll (cmake), vimp.asi (cmake). Output stays under work\modbuild\vimp.
rem Nothing is installed into any game build by this file.
set "H=%~dp0..\.."
set "B=%H%\work\modbuild"
set "V=%B%\vimp\VI-MP"
set "VH=%B%\vimp\vicehook"
set "LOG=%B%\build-vimp-log.txt"
set "PATH=%USERPROFILE%\.cargo\bin;%PATH%"
rem The Rust this PC already has for the layer (no default is set in rustup).
set "RUSTUP_TOOLCHAIN=1.98.1"
set "CMAKE=cmake"
where cmake >nul 2>nul || set "CMAKE=C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
echo Using CMake: %CMAKE% > "%LOG%"
cargo --version >> "%LOG%" 2>&1
rustc --version >> "%LOG%" 2>&1
echo 1/5 libopus source...
powershell -NoProfile -ExecutionPolicy Bypass -File "%V%\tools\fetch-opus.ps1" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
echo OPUS OK >> "%LOG%"
echo 2/5 ViceHook...
"%CMAKE%" -S "%VH%" -B "%VH%\build" -A x64 >> "%LOG%" 2>&1
if errorlevel 1 goto failed
"%CMAKE%" --build "%VH%\build" --config Release --target ViceHook ViceHookLoader >> "%LOG%" 2>&1
if errorlevel 1 goto failed
echo VICEHOOK OK >> "%LOG%"
echo 3/5 server, bots, launcher (cargo build; the first time takes several minutes)...
pushd "%V%"
cargo build --release >> "%LOG%" 2>&1
if errorlevel 1 (popd & goto failed)
echo CARGO BUILD OK >> "%LOG%"
echo 4/5 the project's tests...
cargo test --release -q >> "%LOG%" 2>&1
if errorlevel 1 (echo CARGO TEST FAILED >> "%LOG%") else (echo CARGO TEST OK >> "%LOG%")
popd
echo 5/5 client...
"%CMAKE%" -S "%V%\client" -B "%V%\build\client" -A x64 "-DVICEHOOK_DIR=%VH%" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
"%CMAKE%" --build "%V%\build\client" --config Release >> "%LOG%" 2>&1
if errorlevel 1 goto failed
echo BUILD OK >> "%LOG%"
dir /b "%V%\target\release\*.exe" "%V%\build\client\Release\vimp.asi" "%VH%\build\Release\ViceHook.dll" >> "%LOG%" 2>&1
echo Done. The log is %LOG%
exit /b 0
:failed
echo BUILD FAILED >> "%LOG%"
echo The build failed. The log is %LOG%
exit /b 1
