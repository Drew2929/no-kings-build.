@echo off
setlocal EnableExtensions
title GTA VI - build 4PlayersCoop from source (script hook core + co-op plugin + bridge)
rem Made 2026-12-15. Source: vyksav/4PlayersCoop v1.1.0 "Corresponding Source" zip (GPL-3.0), sha256
rem ec066c88432460f7bdad643d4012c275e16d980a36bfcebdeb80ce75ab67ff91, unpacked in work\modbuild\coop\src.
rem Builds  1. their patched ScriptHook VI core (src\source\scripthook-vi, target shvi_core)
rem         2. their co-op plugin (src\probe -> story_probe.asi)
rem         3. our shvi-bridge.dll (work\modbuild\p2\bridge), which starts the core from larp's mods folder
rem and puts them in work\mods-coop. Their larp.exe is NOT built or used: the layer stays ours.
set "H=%~dp0..\.."
set "W=%H%\work"
set "B=%W%\modbuild"
set "C=%B%\coop"
set "S=%C%\src\source"
set "M=%W%\mods-coop"
set "LOG=%B%\build-coop-log.txt"
mkdir "%M%\shvi\plugins" 2>nul
mkdir "%M%\shvi\natives" 2>nul
set "CMAKE=cmake"
where cmake >nul 2>nul || set "CMAKE=C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
echo Using CMake: %CMAKE% > "%LOG%"
echo 1/3 script hook core...
"%CMAKE%" -S "%S%\scripthook-vi" -B "%C%\build-core" -A x64 -DFETCHCONTENT_FULLY_DISCONNECTED=ON "-DFETCHCONTENT_SOURCE_DIR_MINHOOK=%S%\minhook" "-DFETCHCONTENT_SOURCE_DIR_IMGUI=%S%\imgui" "-DFETCHCONTENT_SOURCE_DIR_ZYCORE=%S%\zycore" "-DFETCHCONTENT_SOURCE_DIR_ZYDIS=%S%\zydis" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
"%CMAKE%" --build "%C%\build-core" --config Release --target shvi_core >> "%LOG%" 2>&1
if errorlevel 1 goto failed
rem The script hook's own sample trainer (181 world/player/vehicle features, F4 opens it), same source tree.
"%CMAKE%" --build "%C%\build-core" --config Release --target trainer >> "%LOG%" 2>&1
if errorlevel 1 goto failed
echo CORE OK >> "%LOG%"
echo 2/3 co-op plugin...
"%CMAKE%" -S "%C%\src\probe" -B "%C%\build-plugin" -A x64 "-DSHVI_SOURCE_DIR=%S%\scripthook-vi" -DLARP_BUILD_SHVI_CAMERA_CORE=OFF >> "%LOG%" 2>&1
if errorlevel 1 goto failed
"%CMAKE%" --build "%C%\build-plugin" --config Release --target story_probe >> "%LOG%" 2>&1
if errorlevel 1 goto failed
echo PLUGIN OK >> "%LOG%"
echo 3/3 bridge...
"%CMAKE%" -S "%B%\p2\bridge" -B "%C%\build-bridge" -A x64 >> "%LOG%" 2>&1
if errorlevel 1 goto failed
"%CMAKE%" --build "%C%\build-bridge" --config Release >> "%LOG%" 2>&1
if errorlevel 1 goto failed
echo BRIDGE OK >> "%LOG%"
set "FOUND="
for /r "%C%\build-core" %%f in (shvi_core.dll) do if exist "%%f" (copy /Y "%%f" "%M%\shvi\shvi_core.dll" >> "%LOG%" 2>&1 & set "FOUND=1")
if not defined FOUND goto failed
set "FOUND="
for /r "%C%\build-plugin" %%f in (story_probe.asi) do if exist "%%f" (copy /Y "%%f" "%M%\shvi\plugins\story_probe.asi" >> "%LOG%" 2>&1 & set "FOUND=1")
if not defined FOUND goto failed
set "FOUND="
for /r "%C%\build-bridge" %%f in (shvi-bridge.dll) do if exist "%%f" (copy /Y "%%f" "%M%\shvi-bridge.dll" >> "%LOG%" 2>&1 & set "FOUND=1")
if not defined FOUND goto failed
set "FOUND="
for /r "%C%\build-core" %%f in (trainer.asi) do if exist "%%f" (copy /Y "%%f" "%M%\shvi\plugins\trainer.asi" >> "%LOG%" 2>&1 & set "FOUND=1")
if not defined FOUND goto failed
copy /Y "%C%\src\runtime\shvi\natives\1794606036.json" "%M%\shvi\natives\1794606036.json" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
if not exist "%M%\shvi\coop.ini" copy /Y "%C%\coop.ini" "%M%\shvi\coop.ini" >> "%LOG%" 2>&1
echo BUILD OK >> "%LOG%"
dir /s /b "%M%" >> "%LOG%" 2>&1
echo Done. The log is %LOG%
exit /b 0
:failed
echo BUILD FAILED >> "%LOG%"
echo The build failed. The log is %LOG%
exit /b 1
