# z39webd — ZX297520 / MZ805 39-port helper daemon (freestanding ARM Linux)
#
# Toolchain: GNU Arm Embedded (tested with arm-none-eabi-gcc 15.2.1)
#   make            build device/z39webd
#   make clean      remove build objects and device/z39webd

CC ?= arm-none-eabi-gcc
CFLAGS ?= -O2 -mthumb -march=armv7-a -mfloat-abi=soft -nostdlib -ffreestanding \
          -fno-builtin -fno-tree-loop-distribute-patterns -Idevice -Wall
LDFLAGS ?= -T device/link.ld -Wl,--build-id=none

SRCS := util proc auth baseband band cell debug nic http routes main web loginpage optimize ttl remote tm
OBJS := $(addprefix build/,$(addsuffix .o,$(SRCS)))
TARGET := device/z39webd

all: $(TARGET)

build/%.o: device/%.c device/z39.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET): $(OBJS) device/syscall.S device/link.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) device/syscall.S

clean:
	rm -rf build $(TARGET)

.PHONY: all clean
