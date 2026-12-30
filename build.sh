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

# gsmtty: dynamic uClibc helper linked against the device's libatutils.so.
# Link-time stubs only provide SONAME/DT_NEEDED entries; the real symbols are
# resolved on the device from /lib. Needed by firmwares that lack /bin/gsmtty
# (REMO / R1869X) and installed by the installer as /etc_rw/sbin/gsmtty.
STRIP="${STRIP:-$(echo "$CC" | sed 's/gcc$/strip/')}"
GB="build/gsmtty_stub"
mkdir -p "$GB"
cat > "$GB/stub_at.c" <<'EOF'
int get_modem_info(char *a, const char *b, void *c) { (void)a; (void)b; (void)c; return 0; }
EOF
cat > "$GB/stub_libc.c" <<'EOF'
typedef unsigned int size_t;
int puts(const char *s) { (void)s; return 0; }
void *malloc(size_t n) { (void)n; return 0; }
int strncmp(const char *a, const char *b, size_t n) { (void)a; (void)b; (void)n; return 0; }
int sprintf(char *d, const char *f, ...) { (void)d; (void)f; return 0; }
void __uClibc_main(void) { }
EOF
cat > "$GB/stub_empty.c" <<'EOF'
int z39_link_stub(void) { return 0; }
EOF
for pair in "libatutils.so:stub_at.c" "libc.so.0:stub_libc.c" "libsoftap.so:stub_empty.c" "libsoft_timer.so:stub_empty.c" "libnvram.so:stub_empty.c"; do
    soname="${pair%%:*}"
    src="${pair##*:}"
    "$CC" -shared -nostdlib -marm -march=armv7-a -mfloat-abi=soft -Wl,-soname,"$soname" -o "$GB/$soname" "$GB/$src"
done
"$CC" -O2 -marm -march=armv7-a -mfloat-abi=soft -fno-pic -fno-builtin -c helper/gsmtty.c -o build/gsmtty.o
"$CC" -marm -march=armv7-a -mfloat-abi=soft -c helper/crt0.S -o build/crt0.o
MSYS_NO_PATHCONV=1 "$CC" -nostdlib -nostartfiles -marm -march=armv7-a -mfloat-abi=soft \
    -Wl,--dynamic-linker=/lib/ld-uClibc.so.0 -Wl,-e,_start -Wl,--no-as-needed \
    -o build/gsmtty build/crt0.o build/gsmtty.o \
    "$GB/libatutils.so" "$GB/libsoftap.so" "$GB/libsoft_timer.so" "$GB/libnvram.so" "$GB/libc.so.0"
if [ -n "$STRIP" ] && command -v "$STRIP" >/dev/null 2>&1; then
    "$STRIP" --strip-all build/gsmtty || true
fi
ls -l build/gsmtty
