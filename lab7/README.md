# Lab 7 · 磁盘管理

在 Lab 6 的调度、睡眠锁和中断处理基础上，实现磁盘块读写、LRU 块缓存和数据块及 inode 位图。块大小为 4096 字节。镜像沿用课程的布局和小端格式，依次存放超级块、inode 位图、inode 区、数据块位图和数据区。[课程指导书](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/393b5226eee758f16f607c22d36faaf3649c5c50) · [Lab 6 实验记录](../lab6/README.md)

## 在 WSL 中运行

```bash
cd /mnt/e/操作系统lab/2026-OS
make run LAB8=0                  # 默认双核，首次生成 build/disk.img
make run LAB8=0 N_BUFFER=8       # 用课程的 8 槽缓存观察 LRU 顺序
make test-lab7                   # 双核自动验收
python3 tests/qemu_lab7.py --cpus 1 2 4 8
```

QEMU 启动后打印超级块布局。用户程序在块 5000 写入 `ABCDEFGH`，清空未被引用的缓存页后读回，同时验证位图分配和释放。通过时打印 `LAB7 PASS`。按 Ctrl+A、X 退出 QEMU。

`make run LAB8=0` 会复用已有镜像。可用 `make disk LAB8=0 DISKIMG=build/fresh.img` 生成另一张镜像，再用 `make run LAB8=0 DISKIMG=build/fresh.img` 启动。默认镜像逻辑大小约 5 GiB。自动测试使用临时镜像，并在同一镜像上重启来验证持久化。日志位于 `build/lab7-tests/`。

## 实现

- QEMU 使用 VirtIO MMIO v2。驱动提交描述符后睡眠，PLIC 把设备中断交给驱动，驱动确认完成后唤醒对应进程。设备支持 FLUSH 时，写入返回前会提交 FLUSH 请求。首进程第一次进入内核返回路径时读取并校验超级块，此时已经可以睡眠等待 I/O。[VirtIO 规范](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
- 缓存的自旋锁保护块号、引用计数和两个 LRU 链表。获取缓冲区时先增加引用计数，再释放自旋锁并获取该缓冲区的睡眠锁。命中时移到活跃链表头。未命中时取非活跃链表尾并读取磁盘。最后一次释放把缓冲区移回非活跃链表头。`flush_buffer` 从非活跃链表尾释放物理页并使缓存失效。
- 位图扫描只覆盖各区域的有效位。位图块的睡眠锁覆盖查找、修改和写入，使并发分配得到不同编号。数据块返回绝对盘块号，inode 从 0 编号。
- 块操作返回进程私有的不透明句柄。子进程从空句柄表开始，进程退出时自动归还所持句柄。持有句柄时再次获取繁忙缓冲区会返回 `-1`，以避免两个持有者互等。写入先将一整块用户数据复制到临时页，整块复制成功后才提交写请求。

## 系统调用

编号 1–10 沿用 Lab 6。下表中失败返回 `-1`。

| 编号 | 调用 | 成功返回 |
| --- | --- | --- |
| 11–12 | `alloc_block()`、`free_block(block)` | 数据块号、0 |
| 13–14 | `alloc_inode()`、`free_inode(inode)` | inode 编号、0 |
| 15 | `show_bitmap(choice)`，0 表示数据块，1 表示 inode | 0 |
| 16 | `get_block(block)` | 当前进程的缓冲区句柄 |
| 17–18 | `read_block(handle, dst)`、`write_block(handle, src)` | 0，每次传输 4096 字节 |
| 19 | `put_block(handle)` | 0 |
| 20 | `show_buffer()` | 0，打印两个 LRU 链表 |
| 21 | `flush_buffer(count)` | 0，最多释放指定数量的缓存页 |

验收覆盖同一镜像重启读回、位图跨块和尾块边界、超级块损坏、缓存满、淘汰顺序、非法指针和句柄、进程退出回收及并发分配。`make test-lab6` 可回归调度与进程生命周期。

## VisionFive2

`make test-vf2 LAB8=0` 交叉编译并检查 ELF 入口、Image 头和 BSS，镜像位于 `target/vf2/kernel/kernel-vf2.bin`。SDIO 驱动使用 MMC1 和 SDHC/SDXC 卡，沿用 U-Boot 初始化过的时钟和引脚，按扇区处理 FIFO 中断。

上板运行 Lab 7 前，核对分区布局并准备独立实验区。构建时指定 `VF2_DISK_LBA` 和 `VF2_DISK_SECTORS`，分别为实验区的起始扇区和长度，长度须为 8 个扇区的整数倍。驱动只访问此范围，任一值为 `0` 时会在驱动访问卡之前停止启动。当前 Ubuntu 卡的根分区覆盖教师文档中的实验区，需要另备实验空间。仅验证板上内核启动时可用 `make test-vf2 LAB7=0` 跳过 Lab 7 磁盘初始化。[VisionFive2 加载流程](../lab5/README.md#visionfive2-上板验收) · [教师的 Lab 7 磁盘布局](https://github.com/2018wzh/ecnu-oslab-2026/blob/lab-7/docs/visionfive2-sd.md)

VisionFive 2 v1.3B 的只读探针已通过 MMC1 FIFO 和 PLIC 读取一个 4 KiB 块，并校验 EFI 分区的 FAT 类型和启动扇区签名。真机写入及重启读回待在独立实验区验收，QEMU 的写入及重启读回已通过。
