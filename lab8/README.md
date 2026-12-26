# Lab 8 · inode、目录与路径

在 Lab 7 的位图和块缓存上实现文件数据读写、inode 生命周期、目录项和绝对路径解析。实验镜像的根目录预置 `.`、`..`、`ABCD.txt` 和 `abcd.txt`。[老师的 Lab 8 指导书](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/0071e8444ce176ffa7132b3cc672bd7f626e6ed4) · [Lab 7 实验记录](../lab7/README.md)

## 在 WSL 中运行

```bash
cd /mnt/e/操作系统lab/2026-OS
make run LAB9=0
make test-lab8
python3 tests/qemu_lab8.py --cpus 1 2 4 8 --stress
```

`make run LAB9=0` 使用双核和 `build/lab8-disk.img`。内核进入首个用户进程前会运行四组实验用例，串口打印 `LAB8 PASS` 后可用 Ctrl+A、X 退出 QEMU。日常启动可用 `LAB8_TEST=0` 关闭实验用例。`make test-lab8` 另用临时镜像检查重启后读回目录和文件，并检查两级间接索引扩张时的空间不足回滚。可通过 `--stress` 运行指导书的 174,940,000 字节读写测试。构建和串口日志位于 `build/lab8-tests/`。

需要重新初始化时选一个新路径，例如先执行 `make disk LAB9=0 DISKIMG=build/lab8-fresh.img`，再执行 `make run LAB9=0 DISKIMG=build/lab8-fresh.img`。旧版 `build/disk.img` 可以用 `make run LAB8=0` 启动，对应回归目标为 `make test-lab7`。

## 实现

- [inode](../kernel/inode.c) 通过 10 个直接指针、2 个一级间接指针和 1 个二级间接指针定位数据。读写按盘块拆分，用户缓冲区通过页表拷贝。扩张时按需分配索引块，空间耗尽时回收本次扩张的未链接块，并返回已写入的字节数。
- [inode 缓存](../kernel/inode.h) 使用自旋锁管理引用计数、睡眠锁保护单个 inode。最后一个引用释放且链接数为零时，清空盘上记录并回收数据块、索引块和 inode 编号。磁盘字段按固定偏移进行小端编码。
- [目录与路径](../kernel/dentry.c) 每个目录使用一个数据块，含 64 个槽位。删除后可复用空槽，目录大小按有效槽计数。绝对路径可以带连续斜杠，父路径解析返回父目录引用和最后一个分量。
- [镜像生成](../tools/mkfs.py) 预置编号 0、1、2 的 inode 和对应位图。默认镜像逻辑大小为 5,373,079,552 字节。

## VisionFive 2

```bash
make test-vf2 LAB9=0
```

交叉编译产物位于 `target/vf2/kernel/kernel-vf2.bin`。该命令编译并检查 ELF 入口、Image 头和 BSS。默认镜像需要 10494296 个连续可用扇区。用 `python3 tools/mkfs.py --inodes 64 --blocks 2300 build/lab8-compact.img` 可以生成 9 MiB 的验收镜像，占 18432 个扇区，也能跑完默认的四组实验用例。

现有 Ubuntu 卡的根分区覆盖课程示例起始扇区 2097152。连接开发板后先只读核对实际分区和卡尾可用范围，再用 `VF2_DISK_LBA` 和 `VF2_DISK_SECTORS` 指定实际实验区，构建内核并写入镜像。[U-Boot 加载流程](../lab5/README.md#visionfive2-上板验收) · [课程 SD 卡布局](https://github.com/2018wzh/ecnu-oslab-2026/blob/lab-7/docs/visionfive2-sd.md)

VisionFive 2 v1.3B 已使用现有 64 GB 卡的未分区卡尾完成默认四组用例。四个 hart 正常启动，inode 回收、直接及两级间接索引读写、目录项操作和绝对路径查找均通过，串口打印 `LAB8 PASS`。
