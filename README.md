# 2026 操作系统实验

课程内核面向 RISC-V，从多核启动、页表和中断做到进程调度与文件系统。完整代码和实验记录在 `lab9` 分支。四组 Lab 9 用例已在 QEMU 和 VisionFive 2 上跑通。[最终版本](https://github.com/Cc726-hub/2026-OS/tree/lab9)

## 运行最终版本

在装好 RISC-V 交叉编译工具链、QEMU 和 Python 3 的 Linux 或 WSL 里执行。[环境配置](https://github.com/Cc726-hub/2026-OS/blob/lab9/lab0/README.md)

```bash
git clone --branch lab9 https://github.com/Cc726-hub/2026-OS.git
cd 2026-OS
make test
```

想在串口里手动跑四组用例，可以执行 `make run`。[串口输入与上板说明](https://github.com/Cc726-hub/2026-OS/blob/lab9/README.md)

## 各章实验

| 实验 | 代码和记录 |
| --- | --- |
| Lab 0 · 环境配置 | [搭建工具链并启动 xv6](https://github.com/Cc726-hub/2026-OS/blob/lab9/lab0/README.md) |
| Lab 1 · 机器启动 | [lab1](https://github.com/Cc726-hub/2026-OS/tree/lab1) |
| Lab 2 · 内存管理 | [lab2](https://github.com/Cc726-hub/2026-OS/tree/lab2) |
| Lab 3 · 中断与异常 | [lab3](https://github.com/Cc726-hub/2026-OS/tree/lab3) |
| Lab 4 · 首个用户进程 | [lab4](https://github.com/Cc726-hub/2026-OS/tree/lab4) |
| Lab 5 · 用户内存与系统调用 | [lab5](https://github.com/Cc726-hub/2026-OS/tree/lab5) |
| Lab 6 · 调度与进程管理 | [lab6](https://github.com/Cc726-hub/2026-OS/tree/lab6) |
| Lab 7 · 磁盘与块缓存 | [lab7](https://github.com/Cc726-hub/2026-OS/tree/lab7) |
| Lab 8 · inode 与目录 | [lab8](https://github.com/Cc726-hub/2026-OS/tree/lab8) |
| Lab 9 · 文件管理与 ELF 装载 | [lab9](https://github.com/Cc726-hub/2026-OS/tree/lab9) |
