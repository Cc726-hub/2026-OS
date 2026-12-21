TOOLPREFIX ?= riscv64-linux-gnu-

CC      := $(TOOLPREFIX)gcc
READELF := $(TOOLPREFIX)readelf
NM      := $(TOOLPREFIX)nm
OBJDUMP := $(TOOLPREFIX)objdump
OBJCOPY := $(TOOLPREFIX)objcopy
QEMU    ?= qemu-system-riscv64

BUILD  := build
KERNEL := $(BUILD)/kernel.elf
CPUS   ?= 2
LAB2_TEST ?= 0
LAB3_TEST ?= 0
LAB4_TEST ?= 0
TEST_CASE ?= 0
CPPFLAGS := -include $(BUILD)/config.h -Iinclude -DUSER_IMAGE='"$(BUILD)/user/init.bin"'

ARCHFLAGS := -march=rv64gc -mabi=lp64d -mcmodel=medany \
             -mno-relax -msmall-data-limit=0

CFLAGS := $(ARCHFLAGS) -std=gnu11 -Og -g \
          -Wall -Wextra -Werror \
          -ffreestanding -fno-builtin -fno-stack-protector \
          -fno-pie -no-pie -MMD -MP

ASFLAGS := $(ARCHFLAGS) -g \
           -ffreestanding -fno-pie -no-pie -MMD -MP

LDFLAGS := $(ARCHFLAGS) -nostdlib -static -no-pie \
           -Wl,--build-id=none,--no-relax,-T,kernel/kernel.ld \
           -Wl,-Map,$(BUILD)/kernel.map

C_SOURCES := kernel/start.c \
             kernel/sbi.c \
             kernel/main.c \
             kernel/uart.c \
             kernel/printf.c \
             kernel/spinlock.c \
             kernel/string.c \
             kernel/pmem.c \
             kernel/kvm.c \
             kernel/lab2_test.c \
             kernel/plic.c \
             kernel/timer.c \
             kernel/trap.c \
             kernel/lab3_test.c \
             kernel/proc.c \
             kernel/user_trap.c \
             kernel/syscall.c \
             kernel/lab4_test.c

ASM_SOURCES := kernel/entry.S kernel/kernel_vector.S kernel/lab3_register_test.S \
               kernel/switch.S kernel/trampoline.S kernel/user_image.S

OBJECTS := $(patsubst kernel/%.c,$(BUILD)/%.o,$(C_SOURCES)) \
           $(patsubst kernel/%.S,$(BUILD)/%.o,$(ASM_SOURCES))

DEPS := $(OBJECTS:.o=.d)

.DEFAULT_GOAL := build

.PHONY: build inspect run test test-lab2 test-lab3 clean FORCE

build: $(KERNEL)

$(BUILD)/.dir:
	mkdir -p $(BUILD)
	touch $@

FORCE:

$(BUILD)/config.h: FORCE | $(BUILD)/.dir
	@printf '#define NCPU %s\n#define LAB2_TEST %s\n#define LAB3_TEST %s\n#define LAB4_TEST %s\n#define TEST_CASE %s\n' '$(CPUS)' '$(LAB2_TEST)' '$(LAB3_TEST)' '$(LAB4_TEST)' '$(TEST_CASE)' > $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

$(BUILD)/%.o: kernel/%.c $(BUILD)/config.h | $(BUILD)/.dir
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: kernel/%.S $(BUILD)/config.h | $(BUILD)/.dir
	$(CC) $(CPPFLAGS) $(ASFLAGS) -c $< -o $@

USER_SOURCES := user/init.c user/syscall.c user/arch/riscv64/entry.S user/register_test.S
USER_HEADERS := user/sys.h user/arch/riscv64/syscall_arch.h include/uapi/syscall.h

$(BUILD)/user/init.elf: $(USER_SOURCES) $(USER_HEADERS) user/arch/riscv64/user.ld $(BUILD)/config.h
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iuser/arch/riscv64 -nostdlib -static \
		-Wl,--build-id=none,--no-relax,-T,user/arch/riscv64/user.ld $(USER_SOURCES) -o $@

$(BUILD)/user/init.bin: $(BUILD)/user/init.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/user_image.o: $(BUILD)/user/init.bin

$(KERNEL): $(OBJECTS) kernel/kernel.ld
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@

inspect: build
	$(READELF) -h $(KERNEL)
	$(NM) -n $(KERNEL)
	$(OBJDUMP) -d $(KERNEL) > $(BUILD)/kernel.asm

run: build
	$(QEMU) \
		-machine virt \
		-bios default \
		-m 130M \
		-smp $(CPUS) \
		-nographic \
		-kernel $(KERNEL)

clean:
	rm -rf -- $(BUILD)

test:
	python3 tests/qemu_lab4.py --cpus $(CPUS)

test-lab3:
	python3 tests/qemu_lab3.py --cpus $(CPUS)

test-lab2:
	python3 tests/qemu_lab2.py --cpus $(CPUS)

-include $(DEPS)
