# 2026 操作系统实验

Lab 9 把四个测试程序放进了磁盘镜像。启动后，首进程用 `fork` 创建子进程，子进程用 `exec` 加载测试程序，首进程用 `wait` 检查退出码。[Lab 9 指导书](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/8dc3abe1738c36574cb586e1437595d6ed21ab5c)

## 运行 Lab 9

在 WSL 的仓库根目录执行。

```bash
make test
make run
```

`make test` 会自动往串口送输入，日志在 `build/lab9-tests/`。手动跑时，看到 `INPUT:` 就输一行文字。接下来四个问题依次输入 `Hello`、`Guess who I am`、`How many free memory left`、`Good job`。出现 `LAB9 PASS` 后按 Ctrl+A、X 退出。

`TEST_CASE=0` 是默认值，跑全部四组。用 1–4 可以只跑对应的一组，例如 `make run TEST_CASE=3`。其他值会在构建前报错。

默认用 `build/lab9-disk.img`。生成镜像时会写入 `ABCD.txt`、`abcd.txt` 和四个 ELF，启动后内核再创建 `/dev`。改了测试程序后，换一个还不存在的镜像路径，例如 `make run DISKIMG=build/lab9-fresh.img`。

## 实现笔记

- 系统调用编号为 1–22，每个进程有 10 个描述符，全局文件表有 128 项。`fork` 和 `dup` 共享同一个打开文件，读写和移动偏移都要拿 inode 的睡眠锁。`wait` 先摘下子进程的文件和 cwd 引用，松开自旋锁后再关闭文件，因为最后一次关闭可能要写盘。[系统调用](kernel/file_syscall.c) · [打开文件表](kernel/file.c)
- 相对路径从 cwd 查起，`print_cwd` 则沿各级目录的 `..` 往回找。删掉最后一个硬链接后，已打开的描述符还能读文件，直到最后一个 inode 引用释放。`lseek` 把偏移限制在文件内，`get_dentries` 按字节返回完整的有效目录项。[路径操作](kernel/path.c) · [目录项](kernel/dentry.c)
- 串口输入在行缓冲中处理退格和 Ctrl+U，回车后唤醒读者。设备的主设备号决定读写操作和打开权限。`/dev/gpt0` 回答内存问题时直接读取两个物理页池的空闲页数。[设备](kernel/device.c) · [控制台](kernel/console.c)
- 内核按平台的物理入口链接，内嵌的 initcode 从用户地址 `0x1000` 开始，最多占一页。磁盘上的 ELF 按程序头映射 RX、R、RW 段，BSS 清零，`argv` 放在按 16 字节对齐的用户栈上。等页表和参数都准备好才替换旧地址空间。[内核布局](kernel/kernel.ld) · [initcode](user/arch/riscv64/user.ld) · [ELF 布局](user/arch/riscv64/elf.ld) · [装载器](kernel/exec.c)

## 测试记录

```bash
python3 tests/qemu_lab9.py --cpus 1 2 4 8
make test-lab8
make test-vf2
```

QEMU 的 1、2、4、8 核都跑完了四组测试。测试还会传入 32 个最长参数，尝试加载普通文本文件，检查父子进程共享偏移、删除后继续读文件，以及描述符用完时的返回值。用同一张镜像重启后，`ABC.txt` 还能读到上次的内容，两张位图也和重启前一致。

`make test-vf2` 检查 ELF 入口、Image 头和 BSS，内核镜像在 `target/vf2/kernel/kernel-vf2.bin`。默认磁盘镜像占 8232 个扇区。上板前按 SD 卡的可用范围设置 `VF2_DISK_LBA` 和 `VF2_DISK_SECTORS`。[U-Boot 加载流程](lab5/README.md#visionfive2-上板验收)

VisionFive 2 v1.3B 的四个 hart 都启动了，串口最后打印 `LAB9 PASS`。这次用的是 SD 卡尾部的空白扇区 112263168–112271399。试验结束时 SBI 复位报 PMIC 读取错误，断电重新插卡后进入 U-Boot，恢复了这 4,214,784 字节并逐字节读回核对。最后开发板回到 Ubuntu 登录提示符。串口记录在 `build/vf2-lab9/board.log`。

## 前几次实验

- [Lab 0 环境配置](lab0/README.md) · [Lab 1 机器启动](lab1/README.md) · [Lab 2 内存管理](lab2/README.md)
- [Lab 3 中断与异常](lab3/README.md) · [Lab 4 首个用户进程](lab4/README.md) · [Lab 5 用户内存与系统调用](lab5/README.md)
- [Lab 6 调度与进程管理](lab6/README.md) · [Lab 7 磁盘与块缓存](lab7/README.md) · [Lab 8 inode 与目录](lab8/README.md)
