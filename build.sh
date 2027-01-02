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
# z39webd — ZX297520 / MZ805 39-port helper daemon (freestanding ARM Linux)
# POSIX shell build script (no make required; works in Git Bash / Linux / macOS).
# Toolchain: GNU Arm Embedded (tested with arm-none-eabi-gcc 15.2.1)
# Output: build/z39webd
set -e
cd "$(dirname "$0")"

CC="${CC:-arm-none-eabi-gcc}"
SRC="daemon"
OUT="build/z39webd"
# -Os + section garbage collection + strip: the daemon ships inside a single compressed
# payload blob stored on a 384KB jffs2 userdata partition; dropping ~32KB (111KB -> ~79KB)
# keeps enough free erase blocks for jffs2 GC after installation.
CFLAGS="-Os -mthumb -march=armv7-a -mfloat-abi=soft -nostdlib -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -ffunction-sections -fdata-sections -I$SRC -Wall"
LDFLAGS="-T $SRC/link.ld -Wl,--build-id=none -Wl,--gc-sections"
LIBGCC="$("$CC" -print-libgcc-file-name)"
SRCS="util proc auth at baseband band cell debug nic http routes main web loginpage optimize ttl remote tm update"
OBJS=""

mkdir -p build
for f in $SRCS; do
    "$CC" $CFLAGS -c "$SRC/$f.c" -o "build/$f.o"
    OBJS="$OBJS build/$f.o"
done
"$CC" $CFLAGS $LDFLAGS -o "$OUT" $OBJS "$SRC/syscall.S" "$LIBGCC"
"${STRIP:-arm-none-eabi-strip}" "$OUT"
ls -l "$OUT"

