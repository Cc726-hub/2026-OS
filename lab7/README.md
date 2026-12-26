# Lab 7 · 磁盘管理

Lab 7 加上了 4096 字节的磁盘块读写。磁盘上依次是超级块、inode 位图、inode 区、数据块位图和数据区。内存里用两条 LRU 链表管理块缓存。[课程指导书](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/393b5226eee758f16f607c22d36faaf3649c5c50)

## 在 WSL 中运行

```bash
make run LAB8=0                  # 默认双核，首次生成 build/disk.img
make run LAB8=0 N_BUFFER=8       # 用课程的 8 槽缓存观察 LRU 顺序
make test-lab7                   # 双核自动验收
python3 tests/qemu_lab7.py --cpus 1 2 4 8
```

启动时先打印超级块布局。示例把 `ABCDEFGH` 写到块 5000，释放该块的缓存页后从盘上读回，再检查位图的分配和释放。出现 `LAB7 PASS` 后按 Ctrl+A、X 退出。

默认镜像是 `build/disk.img`，逻辑大小约 5 GiB。要用新盘，运行 `make run LAB8=0 DISKIMG=build/fresh.img`。自动测试用的是临时镜像，日志在 `build/lab7-tests/`。

## 缓存和 I/O

- QEMU 上的 VirtIO 驱动提交描述符后让进程睡眠，收到设备中断再唤醒它。设备支持 FLUSH 时，写入返回前还会发 FLUSH 请求。超级块由首进程第一次返回用户态前读取，此时已经能睡眠等 I/O。[VirtIO 规范](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
- 找到缓存后先加引用，再放开缓存表的自旋锁，去拿单块的睡眠锁。命中时放到活跃链表头，缺一块时从非活跃链表尾取。最后一个引用释放后移回非活跃链表头。`flush_buffer` 从非活跃链表尾释放物理页并使缓存失效。
- 找位、改位、写回位图块都在位图块的睡眠锁内完成，所以并发分配不会拿到同一个编号。数据块用绝对盘块号，inode 从 0 编号。
- 缓冲区句柄只在打开它的进程中有效，进程退出时归还。已持有句柄的进程遇到另一个繁忙缓冲区时返回 `-1`，防止互相等待。写入时先把完整一块复制到临时页，再提交给磁盘。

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

自动测试在同一张镜像上重启后读回数据，另外检查了位图跨块、超级块损坏、缓存淘汰顺序、非法句柄和进程退出后的回收。

## VisionFive2

`make test-vf2 LAB8=0` 交叉编译并检查 ELF 入口、Image 头和 BSS，镜像位于 `target/vf2/kernel/kernel-vf2.bin`。SDIO 驱动使用 MMC1 和 SDHC/SDXC 卡，沿用 U-Boot 初始化过的时钟和引脚，按扇区处理 FIFO 中断。

上板运行 Lab 7 前，核对分区布局并准备独立实验区。构建时指定 `VF2_DISK_LBA` 和 `VF2_DISK_SECTORS`，分别为实验区的起始扇区和长度，长度须为 8 个扇区的整数倍。驱动只访问此范围，任一值为 `0` 时会在驱动访问卡之前停止启动。当前 Ubuntu 卡的根分区覆盖教师文档中的实验区，需要另备实验空间。仅验证板上内核启动时可用 `make test-vf2 LAB7=0` 跳过 Lab 7 磁盘初始化。[VisionFive2 加载流程](../lab5/README.md#visionfive2-上板验收) · [教师的 Lab 7 磁盘布局](https://github.com/2018wzh/ecnu-oslab-2026/blob/lab-7/docs/visionfive2-sd.md)

Lab 7 上板时用 MMC1 FIFO 和 PLIC 从 EFI 分区读了 4 KiB，核对了 FAT 类型和启动扇区签名。Lab 7 的写入和重启读回记录来自 QEMU。后来在同一块板上用 SD 卡尾部跑了 [Lab 8](../lab8/README.md#visionfive-2) 和 [Lab 9](../README.md#测试记录) 的读写测试。
