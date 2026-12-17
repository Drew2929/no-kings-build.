@echo off
setlocal EnableExtensions
title GTA VI - build the Leonida Unleashed mod menu (SDK host + menu)
rem Made 2026-12-15. Builds the restyled mod menu ("Leonida Unleashed") and the SDK host it needs
rem (rounded boxes + circles for mods, LB/RB change the tab) into work\mods-leo.
rem Sources: work\modbuild\leo\host.cpp, victory_mod_sdk.h, mod.cpp (the old ones are left as they are).
rem Nothing else is changed: no launcher, no save, no game file; work\mods and work\mods-pad stay as they are.
set "H=%~dp0..\.."
set "W=%H%\work"
set "B=%W%\modbuild"
set "L=%B%\leo"
set "S=%B%\sdk-leo-src"
set "MS=%B%\menu-leo-src"
set "M=%W%\mods-leo"
set "LOG=%B%\build-leo-log.txt"
mkdir "%M%" 2>nul
set "CMAKE=cmake"
where cmake >nul 2>nul || set "CMAKE=C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" (
  where cmake >nul 2>nul || (
    for /f "delims=" %%i in ('dir /b /s "%ProgramFiles%\Microsoft Visual Studio\cmake.exe" 2^>nul') do set "CMAKE=%%i"
  )
)
echo Using CMake: %CMAKE% > "%LOG%"
robocopy "%W%\refs\gta6-mod-sdk-8a48ccc" "%S%" /MIR /NFL /NDL /NJH /NJS >> "%LOG%" 2>&1
copy /Y "%L%\host.cpp" "%S%\src\host.cpp" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
copy /Y "%L%\victory_mod_sdk.h" "%S%\include\victory_mod_sdk.h" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
copy /Y "%L%\leonida_p2.h" "%S%\src\leonida_p2.h" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
robocopy "%B%\menu-src" "%MS%" /MIR /NFL /NDL /NJH /NJS >> "%LOG%" 2>&1
copy /Y "%L%\mod.cpp" "%MS%\src\mod.cpp" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
copy /Y "%L%\leonida_p2.h" "%MS%\src\leonida_p2.h" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
set "DEPS="
if exist "%B%\sdk\_deps\minhook-src\CMakeLists.txt" if exist "%B%\sdk\_deps\imgui-src\imgui.cpp" set DEPS="-DFETCHCONTENT_SOURCE_DIR_MINHOOK=%B%\sdk\_deps\minhook-src" "-DFETCHCONTENT_SOURCE_DIR_IMGUI=%B%\sdk\_deps\imgui-src"
echo deps: %DEPS% >> "%LOG%"
echo Building the SDK host...
"%CMAKE%" -S "%S%" -B "%B%\sdk-leo" -A x64 "-DGTA6_MOD_SDK_DEPLOY_DIR=%M%" %DEPS% >> "%LOG%" 2>&1
if errorlevel 1 goto failed
"%CMAKE%" --build "%B%\sdk-leo" --config Release >> "%LOG%" 2>&1
if errorlevel 1 goto failed
echo HOST OK >> "%LOG%"
echo Building the menu...
"%CMAKE%" -S "%MS%" -B "%B%\menu-leo" -A x64 "-DGTA6_MOD_SDK_DEPLOY_DIR=%M%" "-DFETCHCONTENT_SOURCE_DIR_GTA6_MOD_SDK=%S%" >> "%LOG%" 2>&1
if errorlevel 1 goto failed
"%CMAKE%" --build "%B%\menu-leo" --config Release >> "%LOG%" 2>&1
if errorlevel 1 goto failed
echo BUILD OK >> "%LOG%"
dir /s /b "%M%\*.dll" >> "%LOG%" 2>&1
echo Done. The log is %LOG%
exit /b 0
:failed
echo BUILD FAILED >> "%LOG%"
echo The build failed. The log is %LOG%
exit /b 1
