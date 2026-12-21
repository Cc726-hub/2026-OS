# Lab 6 · 进程调度与生命周期

Lab 6 基于 Lab 5 的用户页表、内存分配器和系统调用框架，实现多进程调度、进程创建与退出、条件睡眠与唤醒。[课程课件](https://gitee.com/christinaaa/ecnu-oslab-2026-task/blob/master/lab-ppt/拔尖班-lab-6.pptx) · [课程指导书](https://gitee.com/christinaaa/ecnu-oslab-2026-task/tree/7effc11729eaeb2231d49f0cdcf41619da5e9ca4)

规格提交为 `bfaa25e`。状态转换、锁顺序和失败行为见对应规格。[进程契约](../modules/proc.yaml) · [系统调用契约](../modules/syscall.yaml) · [验收规格](../patches/lab6.yaml)

前序实验记录见 [Lab 4](../lab4/README.md) 和 [Lab 5](../lab5/README.md)。

## 运行与验证

在 Ubuntu/WSL 中进入仓库。

```bash
cd /mnt/e/操作系统lab/2026-OS
make run LAB7=0                # 默认双核，可使用 CPUS=1
make test-lab6                 # 默认双核验收及首进程异常后的存活测试
python3 tests/qemu_lab6.py --cpus 1 2 4 8
```

在 QEMU 中依次按 Ctrl+A、X 退出。默认示例先通过 `getpid` 确认首进程 PID 为 1，再执行两次 `fork`。日志里的 `level-1!`、`level-2!` 和 `level-3!` 分别出现 1、2、4 次。各 hart 可同时输出，行的顺序随调度变化。随后示例检查父子进程的堆、栈和离散映射是否隔离，验证 `wait` 收到退出码 1234，并在子进程睡眠 30 tick 后回收它。结束时打印 `LAB6 PASS`。

测试构建还检查用户态及内核态时钟抢占、睡眠锁竞争、孤儿收养、用户访问异常、进程表满和物理页不足时的回滚。单核测试中的父进程在用户态或内核态忙等时，子进程只能通过时钟抢占获得执行机会。日志位于 `build/lab6-tests/`。

历史回归目标为 `make test-lab2`、`make test-lab3`、`make test-lab4`、`make test-lab5`，各自使用旧实验的构建模式和 ABI。

## 调度与资源所有权

每个启用的 hart 循环扫描 32 个进程槽。调度器持有目标 PCB 锁时将它设为 `RUNNING`，用 `arch_switch` 切到进程的内核栈。让出 CPU、睡眠或退出时，进程在持有同一把 PCB 锁的情况下切回调度器。每个进程槽的内核栈下方有一页未映射的保护页，回收进程后该槽继续复用同一内核栈。

`fork` 深拷贝用户页、寄存器和 mmap 节点，资源齐备后才发布子进程。父进程收到子 PID，子进程的 `a0` 为 0，双方从 `ecall` 后的指令继续。`exit` 保存退出码并将进程置为 `ZOMBIE`。子进程的用户页、页表页、trapframe 和 mmap 节点由 `wait` 回收。若退出码无法复制到用户地址，父进程可以换一个有效地址重试。孤儿由 PID 1 收养。若 PID 1 自身故障，它的 `ZOMBIE` 槽保留到重启，其余进程继续运行。

`wait` 用父进程地址作为睡眠通道。睡眠切换时先取得 PCB 锁，再释放保护等待条件的锁，保证子进程退出时可以找到等待者。睡眠锁使用同样的交接机制，以锁对象为通道。时钟中断在每个 hart 上重装定时器，启动核递增共享 tick 并唤醒时钟等待者。等待进程重新检查经过的 tick 数，达到请求时长才返回。

## 系统调用

Lab 6 使用课程分支的编号。调用号放在 `a7`，参数通过 `a0` 到 `a5` 传递，返回值写入 `a0`，未知调用返回 `-1`。用户示例可以通过 `syscall(SYS_fork)`、`syscall(SYS_wait, &status)` 等形式调用。

| 编号 | 接口 | 约定 |
| --- | --- | --- |
| 1–3 | `brk`、`mmap`、`munmap` | 延续 Lab 5 的作用及返回值 |
| 4–5 | `print_str`、`print_int` | 打印用户字符串或有符号 32 位整数 |
| 6–7 | `getpid`、`fork` | 获取本进程 PID 或创建子进程 |
| 8 | `wait` | 回收已退出的子进程，返回子 PID。传 0 时跳过退出码复制 |
| 9 | `exit` | 记录 32 位退出码并终止当前进程 |
| 10 | `sleep` | 等待指定的共享 tick 数，0 立即返回 |

## VisionFive2

`make test-vf2 LAB7=0` 交叉编译并校验 ELF 入口、RISC-V Image 头和 BSS 范围。镜像位于 `target/vf2/kernel/kernel-vf2.bin`，板上加载流程见 [Lab 5 的 VisionFive2 说明](../lab5/README.md#visionfive2-上板验收)。

VisionFive 2 v1.3B 已通过板载 QSPI U-Boot 将 `LAB6_TEST=1` 镜像加载到 RAM，验证了四 hart 下的 `fork/wait`、睡眠锁、用户态与内核态的时钟抢占、进程容量和资源回收。
