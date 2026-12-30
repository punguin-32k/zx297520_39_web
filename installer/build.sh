#!/bin/sh
# zx297520_39_web - build scripts and project files for the z39webd daemon and web extension
# Copyright (C) punguin-32k 2010~2028
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published
# by the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#
# Contact us at punguin2023@163.com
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
/*
 * Z39WebInstaller - Windows installer for the zx297520_39_web web extension (z39webd, web hook and standalone console)
 * Copyright (C) punguin-32k 2010~2028
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published
 * by the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Contact us at punguin2023@163.com
 */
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
mkdir -p dist/payload/web/hook/js/z39ext dist/payload/web/hook/subpg/z39ext dist/payload/web/hook/tmpl/z39ext
mkdir -p dist/payload/web/console/css dist/payload/web/console/js dist/payload/web/console/assets
cp -f ../LICENSE dist/LICENSE
cp -f ../build/z39webd dist/payload/bin/z39webd
if [ -f ../build/gsmtty ]; then
    cp -f ../build/gsmtty dist/payload/bin/gsmtty
else
    echo "warning: ../build/gsmtty not found; remo / squashfs devices without /bin/gsmtty will not get AT support" >&2
fi
cp -f ../web/hook/js/z39ext/*.js dist/payload/web/hook/js/z39ext/
cp -f ../web/hook/subpg/z39ext/*.html dist/payload/web/hook/subpg/z39ext/
cp -f ../web/hook/tmpl/z39ext/*.html dist/payload/web/hook/tmpl/z39ext/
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
