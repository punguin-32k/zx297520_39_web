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
#
# Toolchain: GNU Arm Embedded (tested with arm-none-eabi-gcc 15.2.1)
#   make            build build/z39webd
#   make clean      remove build objects and build/z39webd

CC ?= arm-none-eabi-gcc
CFLAGS ?= -O2 -mthumb -march=armv7-a -mfloat-abi=soft -nostdlib -ffreestanding \
          -fno-builtin -fno-tree-loop-distribute-patterns -Idaemon -Wall
LDFLAGS ?= -T daemon/link.ld -Wl,--build-id=none

SRCS := util proc auth baseband band cell debug nic http routes main web loginpage optimize ttl remote tm
OBJS := $(addprefix build/,$(addsuffix .o,$(SRCS)))
TARGET := build/z39webd

all: $(TARGET)

build/%.o: daemon/%.c daemon/z39.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET): $(OBJS) daemon/syscall.S daemon/link.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) daemon/syscall.S

clean:
	rm -rf build

.PHONY: all clean
