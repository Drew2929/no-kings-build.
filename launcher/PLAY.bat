@echo off
title GTA VI - NO KINGS BUILD
rem You must have your own copy of the game. This launcher contains no game files and no path to any.
setlocal
set "HERE=%~dp0"
set "GP=%HERE%game-path.txt"
set "LAYER=%HERE%..\victory.exe"
if not exist "%GP%" goto ask
set /p GAME=<"%GP%"
if exist "%GAME%" goto run
echo The game file saved in game-path.txt was not found:
echo   %GAME%
:ask
echo.
echo   ===  NO KINGS BUILD  ===
echo.
echo You need your OWN copy of the game. Type the full path of your game_scarlett_master.exe and press Enter.
set /p GAME=Path: 
set GAME=%GAME:"=%
if not exist "%GAME%" goto missing
>"%GP%" echo %GAME%
:run
if not exist "%LAYER%" goto nolayer
set LARP_UPLOAD_SINGLEFLIGHT=1
set LARP_UPLOAD_AHEAD=1
set LARP_COPIES_PLACED=1
"%LAYER%" run "%GAME%" --execute
goto end
:missing
echo That file does not exist. Nothing was started. This build does not include the game.
goto end
:nolayer
echo The layer program was not found at %LAYER%. Build it from source\layer and put victory.exe one folder above this launcher, with a mods folder beside it.
:end
pause
