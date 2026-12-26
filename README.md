# Lab 9 · 文件管理与全系统整合

内核从磁盘启动用户 ELF 程序，并通过文件描述符访问普通文件、目录和设备。首进程依次 fork、exec、wait，运行课程的四组测试。[Lab 9 指导书](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/8dc3abe1738c36574cb586e1437595d6ed21ab5c) · [Lab 8 实验记录](lab8/README.md)

## 在 WSL 中运行

```bash
cd /mnt/e/操作系统lab/2026-OS
make test
make run
```

`make test` 自动提供串口输入并保存日志。手动运行时，在 `INPUT:` 后输入任意一行，再在 `Q1:` 到 `Q4:` 后依次输入 `Hello`、`Guess who I am`、`How many free memory left`、`Good job`。看到 `LAB9 PASS` 后按 Ctrl+A，再按 X 退出 QEMU。单独运行某组时可用 `make run TEST_CASE=3`，编号范围为 1 到 4。

默认镜像为 `build/lab9-disk.img`。它包含 `ABCD.txt`、`abcd.txt` 和四个可执行文件，`/dev` 由内核启动时建立。改过测试程序后，用新路径启动以导入重新编译的 ELF，例如 `make run DISKIMG=build/lab9-fresh.img`。

## 实现

- 系统调用按课程 ABI 编号 1–22。每进程有 10 个描述符，全局有 128 个打开文件对象。`fork` 和 `dup` 共享打开文件对象，文件偏移和数据读写由 inode 的睡眠锁保护。回收子进程时先摘下文件和 cwd 引用，再释放自旋锁并关闭它们。[系统调用](kernel/file_syscall.c) · [打开文件表](kernel/file.c)
- 绝对路径从根目录开始，相对路径从 cwd 开始。`print_cwd` 沿 `..` 回溯。硬链接共享 inode，空目录可以删除。最后一个名字删除后，磁盘块在最后一个引用释放时回收。`lseek` 将偏移限制在文件大小以内。`get_dentries` 按字节返回完整的有效目录项。[路径操作](kernel/path.c) · [目录项](kernel/dentry.c)
- UART 的接收中断把输入提交到行缓冲，支持退格、Ctrl+U 和回车。设备主设备号决定读写操作和打开权限。`/dev/gpt0` 的内存统计从物理页分配器读取。[设备](kernel/device.c) · [控制台](kernel/console.c)
- 内核链接脚本确定内核物理入口和各段位置，内嵌 initcode 链接在用户地址 `0x1000` 并限制为一页。磁盘中的 ELF 单独链接为 RX、R、RW 段，装载器按程序头映射，清零 BSS，并在 16 字节对齐的用户栈上构建 `argv`。新地址空间构造完成后一次性提交，`exec` 成功后继续使用原有的文件描述符和 cwd。[内核布局](kernel/kernel.ld) · [initcode](user/arch/riscv64/user.ld) · [ELF 布局](user/arch/riscv64/elf.ld) · [装载器](kernel/exec.c)

## 验收

```bash
python3 tests/qemu_lab9.py --cpus 1 2 4 8
make test-lab8
make test-vf2
```

四组测试已在 QEMU 的 1、2、4、8 核配置通过。用例还覆盖了 32 个最大长度的 ELF 参数、装载失败回退、跨进程共享偏移、打开文件的延迟回收和描述符用尽。同一磁盘镜像重启后读回了 `ABC.txt` 的数据，inode 和数据位图核对一致。Lab 5–8 的回归测试也已通过。QEMU 串口日志位于 `build/lab9-tests/`。

`make test-vf2` 检查 ELF 入口、Image 头和 BSS。默认 Lab 9 镜像占 8232 个扇区。上板时根据实际 SD 卡可用范围设置 `VF2_DISK_LBA` 和 `VF2_DISK_SECTORS`。交叉编译产物位于 `target/vf2/kernel/kernel-vf2.bin`。[U-Boot 加载流程](lab5/README.md#visionfive2-上板验收)

VisionFive 2 v1.3B 已启动四个 hart 并跑完四组测试，串口打印 `LAB9 PASS`。镜像临时写入了经核对的未分区卡尾，LBA 为 112263168 到 112271399。临时验收镜像的 SBI 自动复位遇到 PMIC 读取错误，经断电重新插卡后返回 U-Boot。实验区的 4,214,784 字节全部恢复并逐字节读回校验，开发板已进入 Ubuntu 登录界面。本地串口记录位于 `build/vf2-lab9/board.log`。
