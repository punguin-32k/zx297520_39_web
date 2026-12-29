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
