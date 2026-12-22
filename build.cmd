@echo off
setlocal
cd /d "%~dp0" || exit /b 1

if not defined KEROSENE_INC set "KEROSENE_INC=%~dp0..\GTA6-Mods\sdk\kerosene\include"
if not defined VICEHOOK_SDK set "VICEHOOK_SDK=%~dp0..\GTA6-Mods\sdk\vicehook\SDK"

if not exist "%KEROSENE_INC%\kerosene_addon.h" (
  echo [ERROR] kerosene_addon.h not found. Set KEROSENE_INC to the Kerosene include directory.
  exit /b 1
)
if not exist "%VICEHOOK_SDK%\inc\natives.h" (
  echo [ERROR] natives.h not found. Set VICEHOOK_SDK to the ViceHook SDK directory.
  exit /b 1
)
if not exist "%VICEHOOK_SDK%\lib\ViceHook.lib" (
  echo [ERROR] ViceHook.lib not found under VICEHOOK_SDK\lib.
  exit /b 1
)

if not exist release mkdir release

cl /nologo /std:c++17 /O2 /MT /LD /EHsc /utf-8 /D_CRT_SECURE_NO_WARNINGS ^
  /I"%KEROSENE_INC%" /I"%VICEHOOK_SDK%\inc" ^
  src\native_collectibles.cpp /Fo:release\native_collectibles.obj /Fe:release\NativeCollectibles.asi ^
  /link /NOLOGO /Brepro /LIBPATH:"%VICEHOOK_SDK%\lib" ViceHook.lib user32.lib
if errorlevel 1 exit /b %errorlevel%

del /q release\*.obj release\*.exp release\*.lib 2>nul
echo [OK] Built release\NativeCollectibles.asi
exit /b 0
