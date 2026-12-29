#!/bin/sh
# Build the Windows installer (run under Git Bash / MSYS).
#  - compiles src/Z39WebInstaller.cs as net35 (CLR v2, Windows 7 compatible) via the .NET SDK
#  - populates dist/payload from build/z39webd, web/hook/ and web/console/
#  - copies adb.exe + AdbWin*.dll from $ADB_SRC (or the platform-tools dir on PATH) if present
# adb.exe is intentionally NOT tracked by git; supply your own platform-tools at release time.
set -e
cd "$(dirname "$0")"

if [ ! -f ../build/z39webd ]; then
    echo "error: ../build/z39webd not found; run ./build.sh in the repository root first" >&2
    exit 1
fi
if [ ! -f ../version ]; then
    echo "error: ../version not found" >&2
    exit 1
fi

VERSION="$(tr -d ' \r\n\t' < ../version)"
VERSION="${VERSION#v}"
if [ -z "$VERSION" ]; then
    echo "error: ../version is empty" >&2
    exit 1
fi
cat > src/BuildInfo.g.cs <<EOF
namespace Z39Web
{
    internal static class BuildInfo
    {
        public const string Version = "$VERSION";
    }
}
EOF
echo "installer version: $VERSION"

dotnet build -c Release -v m

rm -rf dist/payload
mkdir -p dist/payload/bin dist/adb
mkdir -p dist/payload/web/hook/js/z39ext dist/payload/web/hook/subpg/z39ext
mkdir -p dist/payload/web/console/css dist/payload/web/console/js dist/payload/web/console/assets
cp -f ../build/z39webd dist/payload/bin/z39webd
cp -f ../web/hook/js/z39ext/*.js dist/payload/web/hook/js/z39ext/
cp -f ../web/hook/subpg/z39ext/*.html dist/payload/web/hook/subpg/z39ext/
cp -f ../web/console/index.html ../web/console/favicon.svg dist/payload/web/console/
cp -f ../web/console/css/style.css dist/payload/web/console/css/
cp -f ../web/console/js/app.js dist/payload/web/console/js/
cp -f ../web/console/assets/head_cyan.png dist/payload/web/console/assets/

ADB_SRC="${ADB_SRC:-}"
if [ -z "$ADB_SRC" ] && command -v adb >/dev/null 2>&1; then
    ADB_SRC="$(dirname "$(command -v adb)")"
fi
if [ -n "$ADB_SRC" ] && [ -f "$ADB_SRC/adb.exe" ]; then
    cp -f "$ADB_SRC/adb.exe" "$ADB_SRC/AdbWinApi.dll" "$ADB_SRC/AdbWinUsbApi.dll" dist/adb/ 2>/dev/null || true
else
    echo "warning: adb.exe not found; set ADB_SRC to Android platform-tools to bundle adb" >&2
fi

ls -la dist dist/adb dist/payload dist/payload/bin dist/payload/web
