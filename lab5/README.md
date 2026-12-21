# Lab 5 · 用户态虚拟内存与系统调用

本实验在 `lab4` 的单进程内核上继续实现，沿用 `proczero`、独立用户页表、trampoline 和系统调用 ABI。实验范围以课件和教师分支的五项任务为准。[Lab 5 课件](https://gitee.com/christinaaa/ecnu-oslab-2026-task/blob/master/lab-ppt/拔尖班-lab-5.pdf) · [教师 Lab 5 分支](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/4a0f4b72b17968d1430f32e40d8bef202ae544f4)

设计与验收约定见 `design.yaml`、模块契约 和 [Lab 5 验收](../patches/lab5.yaml)。规格提交为 `929fbf8`，后续单独提交实现。AI 辅助编写代码、测试和文档。前序实验见 [Lab 0](../lab0/README.md)、[Lab 1](../lab1/README.md)、[Lab 2](../lab2/README.md)、[Lab 3](../lab3/README.md) 和 [Lab 4](../lab4/README.md)。

## 编译和验收

在 WSL Ubuntu 中进入仓库，使用已有的 RISC-V 交叉工具链和 QEMU。

```bash
cd /mnt/e/操作系统lab/2026-OS
git switch lab5
make
make run
```

默认启动两个 hart。可用 `make run CPUS=1`、`CPUS=4` 或 `CPUS=8` 切换核数。退出 QEMU 时依次按 Ctrl+A、X。启动后的主要用户态输出如下。

```text
copyin: 1 2 3 4 5
hello, world
LAB5 copy PASS
LAB5 brk PASS
stack: pages=5 fault=...
LAB5 stack PASS
LAB5 mmap PASS
LAB5 user PASS
```

自动验收会从实际 U-mode 发出 `ecall`，也会在内核侧检查 256 个节点的多核并发申请和回收、用户页/页表页/节点耗尽的回滚、页表复制与销毁、非法栈缺页后仍可用的 UART 和时钟。

```bash
make test                     # 双核和非法栈访问
python3 tests/qemu_lab5.py     # 1、2、4、8 hart 和非法栈访问
make test-vf2                 # 交叉编译并校验 VisionFive2 镜像
```

QEMU 验收日志位于 `build/lab5-tests/`。其中测试镜像还会输出 `brk` 堆顶变化及 `mmap/munmap` 的地址和页数。历史回归目标为 `make test-lab2`、`make test-lab3` 和 `make test-lab4`。

## 系统调用与地址空间

用户 `ecall` 陷入时由 trampoline 保存整数寄存器。内核从 trapframe 的 `a7` 和 `a0` 到 `a5` 取调用号与参数，经有界表调用处理函数，再将结果写回 `a0`。仅 `ecall` 使保存的 PC 增加 4。未知号沿用 Lab 4 的 `-1`（`E_NOSYS`）。`print` 读取最多 128 字节（含 NUL），使用内核固定格式输出。

| 区域 | 虚拟地址范围（左闭右开） | 管理方式 |
| --- | --- | --- |
| 用户镜像 | `0x1000` 到 `0x2000` | 一页 RXU |
| 堆 | `0x2000` 到 `MMAP_BEGIN` | `brk(0)` 查询，按字节改变堆顶，按页申请或释放 |
| 离散映射 | `MMAP_BEGIN` 到 `MMAP_END` | 指定页对齐地址或首适应选址，成功返回起始地址，失败返回 0 |
| 用户栈 | `MMAP_END` 到 `TRAPFRAME` | 初始一页，有效 load/store 缺页补齐到目标页，再执行原指令 |
| trapframe / trampoline | 低半区最高两页 | Supervisor 读写 / 读执行 |

课件第 5 页使用空闲区链表示意分配和释放。教师 Lab 5 分支的验收契约要求链表记录**已分配**区间，本实现采用这一约定。相邻同权限区间合并，解除映射时先验证完整覆盖，再裁剪、拆分或删除节点。用户地址复制逐页检查 U 和 R/W 位，后续页面失败时允许保留已复制的前缀。

堆、栈和映射的资源不足路径回收临时数据页和页表页后返回失败。页表复制逐个遍历用户叶项，保留数据与访问权限，并给每个叶项分配独立物理页。销毁时回收用户叶页和各级页表页，trapframe 和 trampoline 由各自所有者管理。非法用户异常会记录 `scause/sepc/stval` 并将唯一进程标记为 `FAULTED`，该 hart 继续处理内核中断。

## VisionFive2 上板验收

```bash
make PLATFORM=vf2
make test-vf2
```

镜像位于 `target/vf2/kernel/kernel-vf2.bin`。ELF 入口为 `0x40200000`，以 `0x40000000` 为 DRAM 基址，管理窗口为 `[0x40200000, 0x48200000)`。使用物理 hart 编号 1–4，按 4 MHz timebase 配置约 100 ms 的时钟间隔。UART0 使用 IRQ 32、32 位寄存器，继承固件波特率。PLIC 按 JH7110 的上下文顺序配置。[JH7110 设备树](https://github.com/torvalds/linux/blob/v6.12/arch/riscv/boot/dts/starfive/jh7110.dtsi) · [StarFive 启动日志](https://github.com/starfive-tech/VisionFive2#running-on-jh7110-visionfive2-board-via-network) · [RISC-V Image 头](https://docs.kernel.org/arch/riscv/boot-image-header.html)

真机加载前，通过 U-Boot 的 `bdinfo`、OpenSBI 日志和板卡匹配的 DTB 核对上述地址窗口、保留区、hart 和 timebase。在页池内时，内核会保留 DTB 占用的用户池页，包括本板常用的 `0x46000000`。确认 U-Boot 保留区、内核映像和 DTB 互不重叠，再从已有的启动分区加载。下列设备号和 DTB 路径按板上实际情况填写。

```text
mmc list
part list mmc <设备号>
setenv kernel_addr_r 0x40200000
setenv fdt_addr_r <已核实的管理窗口外地址>
load mmc <设备号>:<分区号> ${kernel_addr_r} kernel-vf2.bin
load mmc <设备号>:<分区号> ${fdt_addr_r} <板卡匹配的.dtb>
booti ${kernel_addr_r} - ${fdt_addr_r}
```

两条 `load` 均成功后再执行 `booti`，核对 U-Boot 最终传给内核的 DTB 地址。串口以 115200 8N1 记录启动过程，核对 hart 1–4 的启动行、唯一 `proczero`、`LAB5 user PASS`、UART 回显和持续计时。需要在板上同时运行内核侧验收时，构建 `make PLATFORM=vf2 LAB5_TEST=1`，再加载该镜像。[U-Boot booti](https://docs.u-boot.org/en/latest/usage/cmd/booti.html)

QEMU 测试与 VF2 镜像格式校验已通过。VisionFive 2 v1.3B 通过串口加载的 Lab 4/5 联合测试验证了四 hart、用户寄存器和中断，以及 `copyin/copyout`、`brk`、用户栈增长和 `mmap/munmap`。
