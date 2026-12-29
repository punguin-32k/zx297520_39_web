#!/bin/sh
# z39webd — ZX297520 / MZ805 39-port helper daemon (freestanding ARM Linux)
# POSIX shell build script (no make required; works in Git Bash / Linux / macOS).
# Toolchain: GNU Arm Embedded (tested with arm-none-eabi-gcc 15.2.1)
set -e
cd "$(dirname "$0")"

CC="${CC:-arm-none-eabi-gcc}"
CFLAGS="-O2 -mthumb -march=armv7-a -mfloat-abi=soft -nostdlib -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -Idevice -Wall"
LDFLAGS="-T device/link.ld -Wl,--build-id=none"
SRCS="util proc auth baseband band cell debug nic http routes main web loginpage optimize ttl remote tm"
OBJS=""

mkdir -p build
for f in $SRCS; do
    "$CC" $CFLAGS -c "device/$f.c" -o "build/$f.o"
    OBJS="$OBJS build/$f.o"
done
"$CC" $CFLAGS $LDFLAGS -o device/z39webd $OBJS device/syscall.S
ls -l device/z39webd
