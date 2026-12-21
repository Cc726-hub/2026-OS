# Lab 4：第一个用户态进程的诞生

本实验在自己已完成的 Lab 3 内核上创建唯一用户进程 `proczero`，实现独立用户页表、内核上下文切换、U/S 特权级切换和最小系统调用。默认用户程序连续调用两次 `hello()`，内核各输出一行 `proczero: hello world!` 并返回 0，随后用户程序留在 U-mode 循环，继续响应时钟和串口中断。

本实验对应课程 `../ppt/lab-4.pptx`，并核对了[教师 Lab 4 分支](https://github.com/2018wzh/ecnu-oslab-2026/tree/9f8411ec255ad83273bd44bb0055cc299196b06e)的 README、用户 ABI 和汇编接口。保留个人仓库已有的 `kernel/` 布局，没有替换前三次实验的实现。平台仍为 QEMU virt + OpenSBI；未进行 VisionFive2 硬件验证。前序文档：[Lab 0](lab0/README.md)、[Lab 1](lab1/README.md)、[Lab 2](lab2/README.md)、[Lab 3](lab3/README.md)。

## 规格与提交顺序

按照课件的 Spec Coding 要求，先完成并单独提交规格，再实现代码：

- [design.yaml](design.yaml)：平台、内存、机制、系统约束和本章范围。
- [modules/](modules/)：进程、内存、用户陷阱、系统调用 ABI、构建与启动的函数前置条件、作用及后置状态。
- [patches/lab4.yaml](patches/lab4.yaml)：本章增量与验收场景。

教师当前 Lab 4 分支没有提供 YAML 文件，因此这些规格依据课件和教师的 C/汇编接口补齐。规格提交为 `2201db1`，后续实现提交独立保留，所在分支为 `lab4`。AI 辅助完成规格、代码与自动测试；文档中的结果来自本地 WSL/QEMU 实测。

## 编译与运行

在现有 Ubuntu/WSL 中进入仓库：

```bash
make
make run
```

Windows PowerShell 可直接运行：

```powershell
wsl -d Ubuntu -- bash -lc 'cd /mnt/e/操作系统lab/2026-OS && make run'
```

默认双核；可使用 `make run CPUS=1`、`CPUS=4`、`CPUS=8`。QEMU 内存固定为 130 MiB。退出时依次按 Ctrl+A、X。

正常启动的核心输出如下，hart 编号和输出顺序可能变化：

```text
Lab 4: first user process and system calls.
hart 0: Sv39 enabled, satp=...; shared UART is locked.
hart 0: trap entry ready, UART and timer interrupts enabled.
proczero: pid=0 hart=0 entry=0x0000000000001000 user_sp=0x0000003fffffe000
proczero: hello world!
proczero: hello world!
timer: ticks=10 (~1 s)
timer: ticks=20 (~2 s)
```

键盘字符经 UART 中断回显，回车转换为换行。计时输出可能插入输入字符之间。`hello` 是用户通过 `ecall` 请求的内核服务，打印动作发生在内核。OpenSBI 选定的启动核初始化共享资源，hart 0 创建并运行唯一用户进程。其余 hart 在内核中等待并处理本核中断。

## PCB 与虚拟地址空间

`proc_t` 保存进程编号、运行状态、页表、堆顶、用户栈页数、用户陷阱帧、内核栈地址及内核上下文。`current[NCPU]` 记录各核当前进程，`boot_context[NCPU]` 保存切换前的启动执行流。

Sv39 本章使用低半区，`VA_MAX = 1UL << 38`，页面大小 4096 字节。用户页表实际只包含四个叶映射：

| 区域 | 虚拟地址范围（左闭右开） | 用户页表权限 | 说明 |
| --- | --- | --- | --- |
| 最低页 | `0x0000`～`0x1000` | 未映射 | 空指针访问产生页故障 |
| 用户代码、数据、BSS | `0x1000`～`0x2000` | RXU | `USER_ENTRY=0x1000`，与课程单页镜像约定一致 |
| 堆预留区 | `0x2000` 起 | 未映射 | `heap_top=0x2000`，本章不分配堆页 |
| 进程内核栈 | `0x3fffffc000`～`0x3fffffd000` | 未映射 | 仅在内核页表映射 RW，无 U |
| 用户栈 | `0x3fffffd000`～`0x3fffffe000` | RWU | 一页，向低地址增长，不可执行 |
| TRAPFRAME | `0x3fffffe000`～`0x3ffffff000` | RW，无 U | 独占陷阱帧页，U-mode 无法读写 |
| TRAMPOLINE | `0x3ffffff000`～`0x4000000000` | RX，无 U | 两张页表映射到相同物理页 |

用户初始 `sp=TRAPFRAME`，栈顶按 16 字节对齐，压栈后落到其下方的用户栈页。`KSTACK(0)=TRAPFRAME-2*PAGE_SIZE`，内核初始栈顶为 `KSTACK(0)+PAGE_SIZE`；该内核栈下方一页在内核页表中不映射，作为保护页。用户态页表不含内核 RAM、UART 或 PLIC 映射。

内核栈由 `kvm_init()` 从内核池分配一次，`proc_make_first()` 只记录其虚拟地址，避免重复分配。页表和陷阱帧来自内核池，用户镜像与用户栈来自普通池，沿用 Lab 2 分配后整页清零的约定。

## 第一个进程的创建

启动核完成共享初始化和多核唤醒后，hart 0 调用 `proc_make_first()`。

1. 检查调用者为 hart 0 且进程尚未创建，确认嵌入镜像非空、长度不超过一页。
2. 分配已清零的 frame 与页表，映射 trampoline RX、frame RW，均不设 U。
3. 分配并复制单页镜像，再分配用户栈，分别映射 RXU 和 RWU。
4. 设置 `pid=0`、`state=RUNNING`、堆顶、栈页数、用户 PC/SP。
5. 设置 `context.ra=enter_user`、`context.sp=内核栈顶`。
6. 关闭中断，设置本核 `current`，通过 `arch_switch()` 保存启动上下文并切入进程的内核执行流。

本章没有调度循环，启动执行流的 context 仅保存备用，正常情况下不会切回。

构建先把 `user/init.c`、用户库和入口汇编链接为入口在 `0x1000` 的 `init.elf`，再由 `objcopy -O binary` 生成不含 ELF 头的 `init.bin`，由 `kernel/user_image.S` 的 `.incbin` 嵌入内核只读段。链接脚本对代码、数据及 BSS 的总占用执行单页断言，内核另外检查平坦镜像长度。BSS 不要求出现在平坦文件中，复制前清零物理页保证其初值为零。修改用户源码后，构建依赖会重建镜像并重新链接内核。

## context 与 trapframe 的区别

`context_t` 只保存 C ABI 的 `ra`、`sp` 和 `s0`～`s11`，共 112 字节。`arch_switch()` 在 S-mode 内切换执行流，通过恢复 `ra` 并执行 `ret` 到达 `enter_user()`，不切换页表或特权级。

`user_frame_t` 保存异步陷阱需要的全部整数寄存器及返回状态，还包含进入内核所需的四个字段，共 304 字节：

| 字节偏移 | 字段 |
| --- | --- |
| 0～255 | `regs.x[0]`～`regs.x[31]`，其中 x[2] 为用户 sp |
| 256 | `regs.epc`：用户返回 PC |
| 264 | `regs.status`：陷入时的 sstatus |
| 272 | `kernel_satp`：内核页表寄存器值 |
| 280 | `kernel_sp`：进程内核栈顶 |
| 288 | `kernel_entry`：`user_trap` 的内核地址 |
| 296 | `kernel_hart`：用于恢复内核 tp 的 hart 编号 |

C 静态断言核对大小和偏移，防止结构体与汇编不一致。内核通过物理恒等映射访问 frame，用户陷阱入口通过用户页表的固定高地址 `TRAPFRAME` 访问同一物理页。

## U/S 切换与系统调用

首次进入用户态经过：

```text
main -> proc_make_first -> arch_switch -> enter_user
     -> arch_user_return -> 高地址 user_return -> sret -> 用户 _start
```

`enter_user()` 关闭中断并填写 frame 的内核字段。架构返回准备设置高地址 `user_vector` 为 `stvec`，把保存的 PC 写入 `sepc`，清除 `sstatus.SPP/SIE` 并设置 `SPIE`。高地址 `user_return` 切换至用户页表、恢复整数寄存器并 `sret`，硬件据此进入 U-mode。

用户态发出系统调用后经过：

```text
hello -> syscall6 -> arch_syscall6 -> ecall
      -> 高地址 user_vector -> user_trap -> hello/未知号分支
      -> arch_syscall_return -> enter_user -> user_return -> sret
```

`user_vector` 用 `sscratch` 交换并暂存用户 a0，以固定 frame 地址保存用户寄存器、`sepc` 和 `sstatus`；读取内核字段，恢复内核 sp/tp，切换页表后跳到 C handler。用户 tp 不能当作内核 hart 编号，因此必须在调用内核代码前恢复。C handler 首先把 `stvec` 改回 `kernel_vector`，避免内核异常误入用户保存路径。

trampoline 必须在两张页表中具有相同的高地址映射，否则执行 `csrw satp` 后下一条指令可能立刻取指失败。两次页表切换前后均执行 `sfence.vma`，执行新镜像前使用 `fence.i`。

本章系统调用 ABI 与教师分支一致：a7 放调用号，a0～a5 放参数，a0 放有符号返回值。共享头文件 `include/uapi/syscall.h` 只定义调用号和错误值。`SYS_HELLO=0`，无参数，打印问候并返回 0；其他调用号返回 -1。

U-mode `ecall` 的 `scause=8`，`sepc` 指向该条固定 4 字节的指令，因此只有 `arch_syscall_return()` 将保存的 PC 增加 4。时钟和串口中断保持 PC 原值，防止跳过被打断的正常指令。系统调用处理本章保持 SIE 关闭，避免覆盖尚未保存好的返回状态。

正常构建只保存整数上下文，返回用户态时关闭 FS/VS，用户不得使用浮点或向量指令。未开启 SUM，也没有直接解引用用户指针。

## 自动测试与实测结果

默认双核 Lab 4 验收：

```bash
make test
```

完整测试和前序回归：

```bash
python3 tests/qemu_lab4.py --cpus 1 2 4 8
python3 tests/qemu_lab3.py --cpus 1 2 4 8
make test-lab2 CPUS=2
```

也可使用 `make test-lab3 CPUS=2` 运行双核 Lab 3 回归。各测试使用独立 `BUILD` 目录，日志及 `results.json` 分别保存在 `build/lab4-tests/`、`build/lab3-tests/`、`build/tests/`，不覆盖常规 `build/kernel.elf`。

2026-11-03，使用现有 WSL Ubuntu、RISC-V GCC 和 QEMU 实测：Lab 4 的 **原有 17 项**检查、Lab 3 的 **10 项**回归检查、Lab 2 双核的 **24 项**回归检查全部通过，合计 **51 项**。Lab 4 在 1、2、4、8 核下均通过正常启动和测试镜像验证；首轮实测包括非零主核（四核启动 hart 1、八核启动 hart 7、八核上下文测试 hart 2）。

Lab 4 的正常构建验证唯一进程、两次问候、重复 UART 中断回显和系统计时。`LAB4_TEST=1` 时额外启用专用用户镜像与内核检查：

- 核对四个用户叶映射的权限、共享 trampoline 的物理地址、frame 的独占映射，以及内核栈保护页。
- 验证真实 U-mode ecall 和进程内核栈，核对整数现场；用户故意给 gp/tp 设置不同值，确认内核仍使用正确的 hart 编号。
- 用户在返回后核对全部整数寄存器（a0 应为 -1），再跨越约 1 秒的真实用户态定时中断，检查除循环用 t0/t1 外的寄存器和有效 sp。测试构建单独允许 U-mode 读取 time 来确定等待时间，正常构建不依赖该权限。
- 验证用户代码页禁止写入，并检查两次 hello 返回值均为 0。
- 单核测试确认串口中断实际经过用户陷阱入口；多核下 PLIC 可以由任一 hart 领取请求，另验证三批回显均可重复触发。
- 在独立 QEMU 中尝试用户空指针写、内核内存写、trampoline/frame 读取、内核栈写及用户栈执行，核对页故障类型和 stval；另验证特权 CSR 与浮点指令触发非法指令异常。
- 独立构建超限 BSS，确认用户链接器拒绝超过单页的程序。

测试中的 0x7001～0x7003 仍是未知调用，返回 -1；仅条件编译的检查钩子据此核验现场和进度，不增加正常内核的系统调用服务。默认用户程序只有两次 hello 和无限循环。非法用户访问停止该进程，内核继续处理定时器和串口中断。

单核测试日志节选：

```text
LAB4 mappings PASS: isolated user table, shared trampoline, guarded kernel stack
proczero: pid=0 hart=0 entry=0x0000000000001000 user_sp=0x0000003fffffe000
LAB4 ecall frame PASS: all integer registers, gp/tp and ABI args
LAB4 user timer PASS count=5
LAB4 user registers PASS: ecall returns -1, timer preserves context
proczero: hello world!
proczero: hello world!
LAB4 TEST PASS hart=0: two hello returns are zero
LAB4 user external PASS
```

## 文件对应关系

| 文件 | 职责 |
| --- | --- |
| `kernel/proc.h`、`kernel/proc.c` | PCB、独立页表、首进程创建 |
| `kernel/context.h`、`kernel/switch.S` | 内核上下文与同特权级切换 |
| `kernel/trampoline.S` | U-mode 陷阱寄存器保存与恢复、切换页表 |
| `kernel/user_trap.c` | 用户陷阱处理、返回准备 |
| `kernel/syscall.h`、`kernel/syscall.c` | 系统调用寄存器适配、PC 推进、架构返回 |
| `kernel/kvm.c`、`kernel/kernel.ld` | trampoline、内核栈映射与链接边界 |
| `include/uapi/syscall.h`、`user/` | 共享 ABI、用户库和单页程序 |
| `kernel/user_image.S`、`Makefile` | 平坦用户镜像构建与嵌入 |
| `kernel/lab4_test.c`、`user/register_test.S`、`tests/qemu_lab4.py` | 条件编译检查和 QEMU 验收 |

汇编切换与 trampoline 以教师 Lab 4 提供的整数布局为基础，适配现有内核并补充页表切换屏障和链接边界检查。机制理解参考 [xv6 trampoline](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/trampoline.S) 和 [xv6 trap](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/trap.c)。
