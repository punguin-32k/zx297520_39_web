#!/bin/sh
# z39webd — ZX297520 / MZ805 39-port helper daemon (freestanding ARM Linux)
# POSIX shell build script (no make required; works in Git Bash / Linux / macOS).
# Toolchain: GNU Arm Embedded (tested with arm-none-eabi-gcc 15.2.1)
# Output: build/z39webd
set -e
cd "$(dirname "$0")"

CC="${CC:-arm-none-eabi-gcc}"
SRC="daemon"
OUT="build/z39webd"
CFLAGS="-O2 -mthumb -march=armv7-a -mfloat-abi=soft -nostdlib -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -I$SRC -Wall"
LDFLAGS="-T $SRC/link.ld -Wl,--build-id=none"
SRCS="util proc auth baseband band cell debug nic http routes main web loginpage optimize ttl remote tm"
OBJS=""

mkdir -p build
for f in $SRCS; do
    "$CC" $CFLAGS -c "$SRC/$f.c" -o "build/$f.o"
    OBJS="$OBJS build/$f.o"
done
"$CC" $CFLAGS $LDFLAGS -o "$OUT" $OBJS "$SRC/syscall.S"
ls -l "$OUT"
