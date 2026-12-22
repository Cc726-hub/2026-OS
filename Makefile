TOOLPREFIX ?= riscv64-linux-gnu-

CC      := $(TOOLPREFIX)gcc
READELF := $(TOOLPREFIX)readelf
NM      := $(TOOLPREFIX)nm
OBJDUMP := $(TOOLPREFIX)objdump
OBJCOPY := $(TOOLPREFIX)objcopy
QEMU    ?= qemu-system-riscv64

PLATFORM ?= qemu
CPUS   ?= 2
ifeq ($(PLATFORM),qemu)
BUILD := build
KERNEL := $(BUILD)/kernel.elf
HART_SLOTS := $(CPUS)
else ifeq ($(PLATFORM),vf2)
BUILD := target/vf2
KERNEL := $(BUILD)/kernel/kernel-vf2.elf
KERNEL_BIN := $(BUILD)/kernel/kernel-vf2.bin
HART_SLOTS := 5
PLATFORM_FLAGS := -DVISIONFIVE2
else
$(error PLATFORM must be qemu or vf2)
endif

LAB2_TEST ?= 0
LAB3_TEST ?= 0
LAB4_TEST ?= 0
LAB5_TEST ?= 0
LAB6 ?= $(if $(filter 1,$(LAB2_TEST) $(LAB3_TEST) $(LAB4_TEST) $(LAB5_TEST)),0,1)
LAB6_TEST ?= 0
LAB7 ?= $(if $(filter 1,$(LAB6)),$(if $(filter 1,$(LAB6_TEST)),0,1),0)
LAB8 ?= $(LAB7)
LAB8_TEST ?= $(LAB8)
ifeq ($(LAB8),1)
ifneq ($(LAB7),1)
$(error LAB8 requires LAB7=1)
endif
endif
N_BUFFER ?= 16384
DISKIMG ?= $(BUILD)/$(if $(filter 1,$(LAB8)),lab8-disk.img,disk.img)
VF2_DISK_LBA ?= 0
VF2_DISK_SECTORS ?= 0
TEST_CASE ?= 0
CPPFLAGS := $(PLATFORM_FLAGS) -include $(BUILD)/config.h -Iinclude -DUSER_IMAGE='"$(BUILD)/user/init.bin"'

ARCHFLAGS := -march=rv64gc -mabi=lp64d -mcmodel=medany \
             -mno-relax -msmall-data-limit=0

CFLAGS := $(ARCHFLAGS) -std=gnu11 -Og -g \
          -Wall -Wextra -Werror \
          -ffreestanding -fno-builtin -fno-stack-protector \
          -fno-pie -no-pie -MMD -MP

ASFLAGS := $(ARCHFLAGS) -g \
           -ffreestanding -fno-pie -no-pie -MMD -MP

LDFLAGS := $(ARCHFLAGS) -nostdlib -static -no-pie \
           -Wl,--build-id=none,--no-relax,-T,$(BUILD)/kernel.ld \
           -Wl,-Map,$(BUILD)/kernel.map

C_SOURCES := kernel/start.c \
             kernel/sbi.c \
             kernel/main.c \
             kernel/uart.c \
             kernel/printf.c \
             kernel/spinlock.c \
             kernel/sleeplock.c \
             kernel/string.c \
             kernel/pmem.c \
             kernel/kvm.c \
             kernel/lab2_test.c \
             kernel/plic.c \
             kernel/timer.c \
             kernel/trap.c \
             kernel/lab3_test.c \
             kernel/proc.c \
             kernel/uvm.c \
             kernel/mmap.c \
             kernel/user_trap.c \
             kernel/syscall.c \
             kernel/lab4_test.c \
             kernel/lab5_test.c \
             kernel/lab6_test.c \
             kernel/fs.c kernel/buffer.c kernel/virtio.c kernel/sdio.c \
             kernel/inode.c kernel/dentry.c kernel/lab8_test.c

ASM_SOURCES := kernel/entry.S kernel/kernel_vector.S kernel/lab3_register_test.S \
               kernel/switch.S kernel/trampoline.S kernel/user_image.S

OBJECTS := $(patsubst kernel/%.c,$(BUILD)/%.o,$(C_SOURCES)) \
           $(patsubst kernel/%.S,$(BUILD)/%.o,$(ASM_SOURCES))

DEPS := $(OBJECTS:.o=.d)

.DEFAULT_GOAL := build

.PHONY: build inspect run disk test test-lab2 test-lab3 test-lab4 test-lab5 test-lab6 test-lab7 test-vf2 clean FORCE

build: $(KERNEL) $(KERNEL_BIN)

$(BUILD)/.dir:
	mkdir -p $(BUILD)
	touch $@

FORCE:

$(BUILD)/config.h: FORCE | $(BUILD)/.dir
	@printf '#define NCPU %s\n#define LAB2_TEST %s\n#define LAB3_TEST %s\n#define LAB4_TEST %s\n#define LAB5_TEST %s\n#define TEST_CASE %s\n' '$(HART_SLOTS)' '$(LAB2_TEST)' '$(LAB3_TEST)' '$(LAB4_TEST)' '$(LAB5_TEST)' '$(TEST_CASE)' > $@.tmp
	@printf '#define LAB6 %s\n#define LAB6_TEST %s\n' '$(LAB6)' '$(LAB6_TEST)' >> $@.tmp
	@printf '#define LAB7 %s\n#define N_BUFFER %s\n#define VF2_DISK_LBA %s\n' '$(LAB7)' '$(N_BUFFER)' '$(VF2_DISK_LBA)' >> $@.tmp
	@printf '#define LAB8 %s\n#define LAB8_TEST %s\n' '$(LAB8)' '$(LAB8_TEST)' >> $@.tmp
	@printf '#define VF2_DISK_SECTORS %s\n' '$(VF2_DISK_SECTORS)' >> $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

$(BUILD)/%.o: kernel/%.c $(BUILD)/config.h | $(BUILD)/.dir
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: kernel/%.S $(BUILD)/config.h | $(BUILD)/.dir
	$(CC) $(CPPFLAGS) $(ASFLAGS) -c $< -o $@

USER_SOURCES := user/init.c user/lab5.c user/lab6.c user/lab7.c user/syscall.c user/arch/riscv64/entry.S user/register_test.S
USER_HEADERS := user/sys.h user/arch/riscv64/syscall_arch.h kernel/platform.h \
                include/uapi/syscall.h include/uapi/vm.h include/uapi/disk.h

$(BUILD)/user/init.elf: Makefile $(USER_SOURCES) $(USER_HEADERS) user/arch/riscv64/user.ld $(BUILD)/config.h
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(if $(filter 1,$(LAB7)),-Os) -Iuser/arch/riscv64 -nostdlib -static \
		-Wl,--build-id=none,--no-relax,-T,user/arch/riscv64/user.ld $(USER_SOURCES) -o $@

$(BUILD)/user/init.bin: $(BUILD)/user/init.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/user_image.o: $(BUILD)/user/init.bin

$(BUILD)/kernel.ld: kernel/kernel.ld kernel/platform.h $(BUILD)/config.h
	$(CC) $(CPPFLAGS) -E -P -x c $< -o $@

$(KERNEL): $(OBJECTS) $(BUILD)/kernel.ld
	mkdir -p $(@D)
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@

ifeq ($(PLATFORM),vf2)
$(KERNEL_BIN): $(KERNEL)
	$(OBJCOPY) -O binary $< $@

run debug:
	@echo 'PLATFORM=vf2: use U-Boot booti' >&2
	@exit 1
else
ifeq ($(LAB7),1)
run: $(DISKIMG)
QEMU_DISK := -global virtio-mmio.force-legacy=false \
             -drive file="$(DISKIMG)",if=none,format=raw,id=labdisk \
             -device virtio-blk-device,drive=labdisk,bus=virtio-mmio-bus.0
endif
run: build
	$(QEMU) \
		-machine virt \
		-bios default \
		-m 130M \
		-smp $(CPUS) \
		-nographic \
		-kernel $(KERNEL) $(QEMU_DISK)
endif

disk: $(DISKIMG)

$(DISKIMG):
	mkdir -p "$(@D)"
	python3 tools/mkfs.py $(if $(filter 1,$(LAB8)),,--lab7) "$@"

inspect: build
	$(READELF) -h $(KERNEL)
	$(NM) -n $(KERNEL)
	$(OBJDUMP) -d $(KERNEL) > $(BUILD)/kernel.asm

clean:
	rm -rf -- $(BUILD)

test-lab4:
	python3 tests/qemu_lab4.py --cpus $(CPUS)

test:
	python3 tests/qemu_lab8.py --cpus $(CPUS)

test-lab7:
	python3 tests/qemu_lab7.py --cpus $(CPUS)

test-lab6:
	python3 tests/qemu_lab6.py --cpus $(CPUS)

test-lab5:
	python3 tests/qemu_lab5.py --cpus $(CPUS)

test-vf2:
	$(MAKE) PLATFORM=vf2 build
	python3 tests/qemu_lab5.py --vf2

test-lab3:
	python3 tests/qemu_lab3.py --cpus $(CPUS)

test-lab2:
	python3 tests/qemu_lab2.py --cpus $(CPUS)

-include $(DEPS)
