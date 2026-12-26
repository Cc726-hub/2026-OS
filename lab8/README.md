# Lab 8 · inode、目录与路径

有了块读写以后，这一章用 inode 把盘块串成文件，再用目录项把名字和 inode 编号连起来。根目录里预置 `.`、`..`、`ABCD.txt` 和 `abcd.txt`。[Lab 8 指导书](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/0071e8444ce176ffa7132b3cc672bd7f626e6ed4)

## 在 WSL 中运行

```bash
make run LAB9=0
make test-lab8
python3 tests/qemu_lab8.py --cpus 1 2 4 8 --stress
```

双核默认用 `build/lab8-disk.img`。进入首个用户进程前会跑四组用例，打印 `LAB8 PASS` 后按 Ctrl+A、X 退出。自动测试还会换用临时镜像检查重启读回，以及间接索引扩张时磁盘用完的情况。`--stress` 会再读写 174,940,000 字节，日志在 `build/lab8-tests/`。

需要一张新镜像时，换个镜像路径，比如 `make run LAB9=0 DISKIMG=build/lab8-fresh.img`。只想启动内核可以设 `LAB8_TEST=0`。

## 文件在盘上怎么存

- inode 有 10 个直接指针、2 个一级间接指针和 1 个二级间接指针。读写时按盘块拆开，用户缓冲区通过页表复制。扩展文件时如果盘满了，就归还还没接进索引的块，返回已经写入的字节数。[inode](../kernel/inode.c)
- 缓存表的自旋锁管引用计数，每个 inode 的睡眠锁管它的数据。链接数和引用数都归零后，清掉磁盘记录，再回收数据块、索引块和 inode 编号。盘上字段按固定偏移用小端存放。[inode 缓存](../kernel/inode.h)
- 一个目录占一块，有 64 个槽。删除后可以重用这个槽，目录大小按有效项计算。解析绝对路径时会跳过重复的斜杠，查父目录的接口还会给出最后一段名字。[目录项](../kernel/dentry.c)
- 镜像生成时写好编号 0、1、2 的 inode 和位图。默认镜像的逻辑大小是 5,373,079,552 字节。[mkfs](../tools/mkfs.py)

## VisionFive 2

```bash
make test-vf2 LAB9=0
```

交叉编译产物位于 `target/vf2/kernel/kernel-vf2.bin`。该命令编译并检查 ELF 入口、Image 头和 BSS。默认镜像需要 10494296 个连续可用扇区。用 `python3 tools/mkfs.py --inodes 64 --blocks 2300 build/lab8-compact.img` 可以生成 9 MiB 的验收镜像，占 18432 个扇区，也能跑完默认的四组实验用例。

现有 Ubuntu 卡的根分区覆盖课程示例起始扇区 2097152。连接开发板后先只读核对实际分区和卡尾可用范围，再用 `VF2_DISK_LBA` 和 `VF2_DISK_SECTORS` 指定实际实验区，构建内核并写入镜像。[U-Boot 加载流程](../lab5/README.md#visionfive2-上板验收) · [课程 SD 卡布局](https://github.com/2018wzh/ecnu-oslab-2026/blob/lab-7/docs/visionfive2-sd.md)

上板时用了 64 GB 卡的未分区卡尾。VisionFive 2 v1.3B 的四个 hart 都起来了，inode 回收、直接和两级间接索引、目录项、绝对路径四组用例跑完后，串口打印了 `LAB8 PASS`。
