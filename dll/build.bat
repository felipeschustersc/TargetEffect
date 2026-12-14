@echo off
rem Builds TargetEffect.dll (32-bit) with zig cc.
rem Usage: build.bat [client system folder]   - the DLL and TargetEffect.ini are copied there when given (the ini
rem only when missing). The ring image (skin\target_ring.png) is built into the DLL.
rem Needs: zig (https://ziglang.org). Set ZIG to the full path of zig.exe if it is not in the PATH.
rem The game loads the DLL once l2.exe imports it:
rem   py -3 tools\add_import.py <path to l2.exe>
if "%ZIG%"=="" set ZIG=zig
set CLIENT=%~1

cd /d "%~dp0"
echo [1/2] Compiling TargetEffect.dll...
%ZIG% cc -target x86-windows-gnu -O2 -std=gnu23 -shared -Iminhook\include -o TargetEffect.dll src\main.c minhook\buffer.c minhook\hook.c minhook\trampoline.c minhook\hde\hde32.c -luser32 || goto :fail

if "%CLIENT%"=="" goto :done
echo [2/2] Copying to %CLIENT%...
copy /y TargetEffect.dll "%CLIENT%\TargetEffect.dll" || goto :fail
if not exist "%CLIENT%\TargetEffect.ini" copy /y TargetEffect.ini "%CLIENT%\TargetEffect.ini"

:done
echo [OK] TargetEffect.dll built.
exit /b 0

:fail
echo [ERROR] Build failed.
exit /b 1
