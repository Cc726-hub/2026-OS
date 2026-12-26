# Lab 1 机器启动

从 OpenSBI 进入 `main` 后，主核打印问候并启动其他 hart。各 hart 共用一个 UART，所以用自旋锁把每次 `printf` 的输出串起来。

## 启动过程

内核从物理地址 `0x80200000` 的 `_entry` 启动。OpenSBI 切到 S-mode，`a0` 里是 hart 编号，`a1` 里是设备树地址。`entry.S` 给每个 hart 留 16 KiB 启动栈，主核清 BSS，`start.c` 设置早期异常入口，然后进入 `main`。

主核用 SBI HSM 从 `secondary_entry` 启动其他 hart。共享初始化结束后，主核用 release 发布完成标志，从核用 acquire 等到标志再继续。串口用 QEMU virt 上的 16550，`printf` 支持 `%d`、`%x`、`%p`、`%c`、`%s` 和 `%%`。拿打印锁前先关本核中断，允许嵌套，最后一次释放时恢复中断状态。

## 目录说明

    Makefile             编译、检查和运行规则
    kernel/kernel.ld     内核内存布局
    kernel/entry.S       OpenSBI 冷启动、从核入口、BSS 清零和各 hart 的栈
    kernel/start.c       S-mode 状态初始化和启动信息定义
    kernel/boot.h        启动入口与主核、设备树地址声明
    kernel/param.h       CPU 数量约束和栈大小
    kernel/sbi.c         通过 SBI HSM 启动从核
    kernel/main.c        Lab 1 主流程和输出测试
    kernel/riscv.h       RISC-V 控制寄存器操作
    kernel/uart.c        UART 轮询驱动
    kernel/printf.c      格式化输出
    kernel/spinlock.c    自旋锁和中断嵌套控制

## 编译与运行

在 WSL 的仓库根目录运行。

```bash
git switch lab1
make run
```

退出 QEMU 时按 Ctrl+A、X。

QEMU 使用 `-bios default` 加载 OpenSBI。双核启动时能看到一条 `Hello, OS!`、一行格式测试和两个 hart 各自的一行输出。

可用 `make run CPUS=4` 改为四核运行。CPU 数量同时用于编译和 QEMU 配置，修改后会自动重编译相关代码；支持 1～8 个连续编号的 QEMU hart。

## 启动验证

QEMU 8.2.2 下测了 1、2、4、8 核，各 hart 的串口行都能完整打印。四核有一次从 hart 1 启动，其余三个 hart 也都进入了 `main`。从 1、4、8 核切回默认双核后，构建会更新 CPU 配置。

ELF 检查确认入口为 0x80200000，所有 LOAD 段均位于该地址或之后；每核栈大小为 16 KiB，BSS 边界按 8 字节对齐，内核结束地址按 4 KiB 对齐。内核反汇编中不再包含 mhartid、mstatus、mepc、mret 或 PMP 配置等 M-mode 启动操作。

## 与 Lab 2 的衔接

当前内存布局与课程 Lab 2 的 OpenSBI 方案一致：RAM 起点为 0x80000000，内核起点为 0x80200000，前面的区域留给固件。`_kernel_end` 已按 4 KiB 对齐，并覆盖内核代码、数据、启动栈和 BSS，可以用于确定后续物理页分配器的起点。

保存的 `boot_dtb` 来自冷启动的 `a1`。从核入口收到的 `a1` 是调用 SBI HSM 时传的 opaque 参数。

## 检查 ELF

执行以下命令可以查看 ELF 入口、符号地址并生成反汇编文件 build/kernel.asm：

    make inspect
