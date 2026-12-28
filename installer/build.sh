#!/bin/sh
# Build the Windows installer (run under Git Bash / MSYS).
#  - compiles src/Z39WebInstaller.cs as net35 (CLR v2, Windows 7 compatible) via the .NET SDK
#  - populates dist/payload from device/z39webd and web_hook/
#  - copies adb.exe + AdbWin*.dll from ADB_SRC (default C:/Android/platform-tools) if present
# adb.exe is intentionally NOT tracked by git; supply your own platform-tools at release time.
set -e
cd "$(dirname "$0")"

dotnet build -c Release -v m

mkdir -p dist/payload/js/z39ext dist/payload/subpg/z39ext dist/adb
cp -f ../device/z39webd dist/payload/z39webd
cp -f ../web_hook/js/z39ext/*.js dist/payload/js/z39ext/
cp -f ../web_hook/subpg/z39ext/*.html dist/payload/subpg/z39ext/

ADB_SRC="${ADB_SRC:-C:/Android/platform-tools}"
if [ -f "$ADB_SRC/adb.exe" ]; then
    cp -f "$ADB_SRC/adb.exe" "$ADB_SRC/AdbWinApi.dll" "$ADB_SRC/AdbWinUsbApi.dll" dist/adb/ 2>/dev/null || true
fi

ls -la dist dist/adb dist/payload
