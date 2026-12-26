# Lab 0 操作系统实验环境配置

在 Windows 的 WSL2 里装好工具链，用 MIT 6.S081 2021 的 xv6 跑一次编译和启动。xv6 放在 `~/Work/xv6-labs-2021`，课程内核从 Lab 1 开始在本仓库编写。

## 实验环境

| 项目 | 配置 |
| --- | --- |
| 宿主系统 | Windows + WSL2 |
| Linux 发行版 | Ubuntu 24.04.4 LTS |
| Linux 内核 | 6.6.87.2-microsoft-standard-WSL2 |
| 目标架构 | RISC-V 64 位 |
| RISC-V GCC | 10.5.0 |
| GNU Binutils | 2.42 |
| QEMU | 8.2.2 |
| GDB | 15.1（支持 `riscv:rv64`） |
| Git | 2.43.0 |

## 安装开发工具

```bash
sudo apt update
sudo apt install -y \
  git \
  build-essential \
  gdb-multiarch \
  qemu-system-misc \
  gcc-riscv64-linux-gnu \
  binutils-riscv64-linux-gnu \
  pkg-config \
  libglib2.0-dev \
  libpixman-1-dev
```

装完可以查一下版本。

```bash
riscv64-linux-gnu-gcc --version
riscv64-linux-gnu-ld --version
qemu-system-riscv64 --version
gdb-multiarch --version
git --version
```

## GCC 版本兼容处理

Ubuntu 24.04 默认提供 GCC 13。该版本会对 xv6 2021 的 `user/sh.c` 报告 `-Winfinite-recursion`，而 xv6 使用了 `-Werror`，所以警告会使编译中止。

安装 RISC-V GCC 10，并让 xv6 的构建命令找到它。

```bash
sudo apt install -y gcc-10-riscv64-linux-gnu
sudo ln -sf \
  /usr/bin/riscv64-linux-gnu-gcc-10 \
  /usr/local/bin/riscv64-linux-gnu-gcc
riscv64-linux-gnu-gcc --version
```

当时安装的版本是 GCC 10.5.0，用它重新编译 `util` 就通过了。

## 编译和启动 xv6

```bash
mkdir -p ~/Work
cd ~/Work
git clone git://g.csail.mit.edu/xv6-labs-2021
cd xv6-labs-2021
git checkout util
git branch --show-current
make clean
make qemu
```

终端中看到多核启动，然后进入 xv6 shell。

```text
xv6 kernel is booting

hart 1 starting
hart 2 starting
init: starting sh
$
```

![xv6 在 QEMU 中成功启动](../picture/xv6-qemu-boot.png)

按 Ctrl+A、X 退出 QEMU。调试时用 `gdb-multiarch`，它识别 `riscv:rv64`。

## 参考资料

- [MIT 6.S081 Fall 2021](https://pdos.csail.mit.edu/6.828/2021/)
- [MIT 6.S081 2021 Tools](https://pdos.csail.mit.edu/6.828/2021/tools.html)
- [MIT 6.S081 2021 Lab util](https://pdos.csail.mit.edu/6.828/2021/labs/util.html)
