# Lab9：死锁、锁顺序与安全状态

> **实验目标**：观察双锁反向获取导致的循环等待死锁，验证固定锁序与按锁地址排序两种死锁预防方法，并通过小规模资源表推演安全状态与资源请求的试分配。
>
> **执行环境**：在前序实验使用的 Ubuntu 虚拟机中，通过 GCC 编译并运行仓库提供的 C 程序，并使用 `timeout` 限制死锁演示程序的运行时间。
>
> **实验安排**：第 08 次课后 45 分钟用于环境准备和记录 A 至 D。结果分析、截图整理与报告提交可在课后完成。
>
> **提交材料**：实验报告 `Lab9.md` 及 `imgs` 目录下的两张运行截图。

## 一、实验文件

- `deadlock.c` 按相反顺序获取两把互斥锁，用于观察循环等待与死锁现象（对应 OSTEP Fig 32.6）。
- `lock_order.c` 统一两个线程获取两把锁的先后顺序，用于对照验证破坏循环等待的效果（对应 OSTEP §32.3）。
- `lock_addr.c` 在同一函数中按锁对象的内存地址大小排序加锁，用于验证调用方反向传参时如何自动维持全局锁序（对应 OSTEP §32.3）。
- `common_threads.h` 提供创建线程、等待线程及操作互斥锁的宏，与前两次实验一致。

### 阅读本实验 C 程序的新增写法

本实验沿用 Lab7 的线程与互斥锁接口，新增以下三项写法与工具。步骤 2、3、5 分别给出三个程序的完整代码。先通读代码，再结合下方说明理解执行过程，完成预测后在 Ubuntu 终端编译运行。

- **`sleep(1)` 与 `fflush(stdout)`。** `sleep(1)` 定义在 `<unistd.h>` 中，使当前线程暂停 1 秒，用来在获取第一把锁后留出交错窗口，稳定复现课本中的等待关系；`fflush(stdout)` 立即将标准输出缓冲区的内容写出到终端，确保程序在被 `timeout` 终止前保留已经打印的关键日志。
- **`timeout` 与退出状态 `124`。** Ubuntu 中的 `timeout 时长 命令` 用于限制程序的最长运行时间。若程序在限时内自行结束，`echo $?` 返回程序本身的退出状态（正常为 `0`）；若超时仍未结束而被 `timeout` 强制终止，`echo $?` 返回 `124`。
- **锁指针与地址比较（`m1 > m2`）。** `pthread_mutex_t *m1` 是指向互斥锁对象的指针，`&L1` 取得互斥锁 `L1` 的内存地址。通过比较两个指针地址的大小（`m1 > m2`），即使调用方按相反顺序传入两把锁，函数内部仍能始终先获取地址较大的锁，再获取地址较小的锁。`printf` 中的 `%p` 以十六进制输出指针地址。

## 二、实验步骤

### 步骤 1：准备本机报告和 Ubuntu 实验目录

**本机（Windows 或 macOS）**：在本人“10 位学号＋姓名”目录中建立 `Lab9/imgs`。将 `homework/Lab9/Lab9.md` 复制到本人目录下的 `Lab9` 文件夹，在副本中填写实验记录。

**Ubuntu 终端**：创建并进入实验目录。

```bash
mkdir -p ~/os-labs/Lab9
```

```bash
cd ~/os-labs/Lab9
```

**文件传输**。使用 scp 时，在本机仓库根目录执行以下命令，将占位的用户名和 IP 地址替换为虚拟机的实际值。使用 VS Code Remote-SSH 时，连接 Ubuntu 并将这四个文件上传至 `~/os-labs/Lab9/`。

```bash
scp homework/Lab9/deadlock.c homework/Lab9/lock_order.c homework/Lab9/lock_addr.c homework/Lab9/common_threads.h Ubuntu用户名@虚拟机IP:~/os-labs/Lab9/
```

在 **Ubuntu 终端**执行以下命令，确认四个文件均存在且大小大于 0，并确认 `timeout` 工具可用。后续命令在该目录中逐条执行。

```bash
ls -l deadlock.c lock_order.c lock_addr.c common_threads.h
```

```bash
timeout --version
```

### 步骤 2：观察双锁反向获取导致的死锁

**程序功能。** 主线程创建 `thread1`（`T1`）和 `thread2`（`T2`）两个工作线程。两个线程都需要同时持有互斥锁 `L1` 和 `L2`，但获取顺序相反：`T1` 先取 `L1` 再取 `L2`，`T2` 先取 `L2` 再取 `L1`。每个线程拿到第一把锁后调用 `sleep(1)`，使两个线程在请求第二把锁之前各自持有第一把锁。

**`deadlock.c` 完整代码**

```c
// OSTEP, chapter 32, figure 32.6 (deadlock.c).
#include <stdio.h>
#include <unistd.h>
#include "common_threads.h"

pthread_mutex_t L1 = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t L2 = PTHREAD_MUTEX_INITIALIZER;

void *thread1(void *arg) {
    Pthread_mutex_lock(&L1);
    printf("T1: acquired L1, waiting for L2\n");
    fflush(stdout);
    sleep(1);
    Pthread_mutex_lock(&L2);
    printf("T1: acquired both L1 and L2\n");
    Pthread_mutex_unlock(&L2);
    Pthread_mutex_unlock(&L1);
    return NULL;
}

void *thread2(void *arg) {
    Pthread_mutex_lock(&L2);
    printf("T2: acquired L2, waiting for L1\n");
    fflush(stdout);
    sleep(1);
    Pthread_mutex_lock(&L1);
    printf("T2: acquired both L2 and L1\n");
    Pthread_mutex_unlock(&L1);
    Pthread_mutex_unlock(&L2);
    return NULL;
}

int main(void) {
    pthread_t p1, p2;
    printf("main: begin\n");
    fflush(stdout);
    Pthread_create(&p1, NULL, thread1, NULL);
    Pthread_create(&p2, NULL, thread2, NULL);
    Pthread_join(p1, NULL);
    Pthread_join(p2, NULL);
    printf("main: done\n");
    return 0;
}
```

**代码讲解**

> **声明两把共享互斥锁**
>
> ```c
> pthread_mutex_t L1 = PTHREAD_MUTEX_INITIALIZER;
> pthread_mutex_t L2 = PTHREAD_MUTEX_INITIALIZER;
> ```
>
> `L1` 和 `L2` 是两把独立的共享互斥锁，定义在函数外，供两个线程共同竞争。每把锁在同一时刻最多只能被一个线程持有。

> **两个线程以相反顺序加锁**
>
> ```c
> // thread1：先 L1 后 L2
> Pthread_mutex_lock(&L1);
> printf("T1: acquired L1, waiting for L2\n");
> fflush(stdout);
> sleep(1);
> Pthread_mutex_lock(&L2);
>
> // thread2：先 L2 后 L1
> Pthread_mutex_lock(&L2);
> printf("T2: acquired L2, waiting for L1\n");
> fflush(stdout);
> sleep(1);
> Pthread_mutex_lock(&L1);
> ```
>
> `T1` 获取 `L1` 后休眠 1 秒，在此期间 `T2` 获取 `L2` 并同样休眠 1 秒。两者醒来后，`T1` 在持有 `L1` 的同时阻塞等待 `L2`，`T2` 在持有 `L2` 的同时阻塞等待 `L1`。由于两处解锁语句都在获取第二把锁之后，双方永远无法继续推进。

> **主线程等待结束**
>
> ```c
> Pthread_create(&p1, NULL, thread1, NULL);
> Pthread_create(&p2, NULL, thread2, NULL);
> Pthread_join(p1, NULL);
> Pthread_join(p2, NULL);
> printf("main: done\n");
> ```
>
> 主线程通过 `Pthread_join` 等待两个工作线程结束。一旦 `T1` 和 `T2` 发生死锁，主线程也会一直停在 `Pthread_join`，无法输出 `main: done`，因此必须使用 `timeout` 限制运行时间。

**记录 A（循环等待与死锁观测）**　运行前先根据代码写出预测，填写两个线程各自的加锁顺序，以及在 `timeout 3s` 下预计是否能自行结束和预期的退出状态。

| `T1` 先取 / 后取 | `T2` 先取 / 后取 | 预计程序能否自行结束 | 预计 `timeout 3s` 后的 `$?` |
| :--- | :--- | :--- | :--- |
| `L1` → `L2` | `L2` → `L1` | 不能。两个线程各自持有对方正在请求的锁，都阻塞在第二次 `Pthread_mutex_lock` 处，`Pthread_join` 也永不返回 | `124` |

编译程序并检查退出状态。

```bash
gcc -Wall -pthread deadlock.c -o deadlock
```

```bash
echo $?
```

编译退出状态为 `0` 后，使用 `timeout 3s` 运行 `./deadlock`，等待提示符返回后立即检查退出状态。

```bash
timeout 3s ./deadlock
```

```bash
echo $?
```

按本人终端实际输出填写下方观察表：

| `T1` 输出日志 | `T2` 输出日志 | 是否出现 `acquired both` 或 `main: done` | 实际退出状态（`$?`） |
| :--- | :--- | :--- | :--- |
| `main: begin` 之后为 `T1: acquired L1, waiting for L2`，再无后续输出 | `main: begin` 之后为 `T2: acquired L2, waiting for L1`，再无后续输出 | 均未出现 | `124` |

终端先由主线程输出 `main: begin`，随后 `T1` 与 `T2` 各自只打印了“已经拿到第一把锁”这一行，两条 `acquired both` 与末行 `main: done` 始终没有出现；三秒到时 `timeout` 强制结束进程，命令提示符立即返回，`$?` 为 `124`。编译时 `echo $?` 为 `0`，说明程序本身编译无误，`124` 与编译无关。

对照 OSTEP Fig 32.7（死锁依赖图），填写下表描述两个线程之间的循环等待关系，并在随后的表格中填入四个死锁必要条件在本例中的具体证据：

| 线程 | 已持有的锁（Holds） | 正在请求的锁（Wants） | 等待释放该锁的线程 |
| :--- | :--- | :--- | :--- |
| `T1` | `L1` | `L2` | `T2`（`L2` 由 `T2` 持有） |
| `T2` | `L2` | `L1` | `T1`（`L1` 由 `T1` 持有） |

| 必要条件 | 在 `deadlock.c` 中的具体证据 |
| :--- | :--- |
| 互斥（Mutual exclusion） | `L1`、`L2` 是两把 `pthread_mutex_t` 互斥锁，同一时刻最多被一个线程持有。`T1` 持有 `L1` 期间，`T2` 执行 `Pthread_mutex_lock(&L1)` 只能阻塞，无法与 `T1` 同时进入临界区。 |
| 占有并等待（Hold-and-wait） | `T1` 在 `Pthread_mutex_lock(&L1)` 成功之后才去申请 `L2`，申请时并不释放已经到手的 `L1`；`T2` 同样在持有 `L2` 的状态下等待 `L1`。两处 `sleep(1)` 正是用来保证双方都先拿到第一把锁再申请第二把。 |
| 不可抢占（No preemption） | `pthread_mutex_lock` 是阻塞式接口，既无超时也无强制夺取语义，内核不会把已分配的互斥锁从持有者手中收回。`T1` 唯一的 `Pthread_mutex_unlock(&L1)` 写在 `Pthread_mutex_lock(&L2)` 之后，因此永远执行不到；`L1` 一旦被持有，只有 `T1` 自己能释放，而 `T1` 已经阻塞。 |
| 循环等待（Circular wait） | 依赖环 `T1 →（等 L2）→ T2 →（等 L1）→ T1`：`T1` 等的是 `T2` 手里的 `L2`，`T2` 等的是 `T1` 手里的 `L1`，环上没有可以打破的出口，也没有第三个线程持有环外资源。 |

### 步骤 3：使用固定锁顺序消除循环等待

**程序功能。** `lock_order.c` 保持相同的两把锁、`sleep(1)` 延迟与输出结构，仅将 `thread2` 的加锁顺序修改为与 `thread1` 相同的“先 `L1` 后 `L2`”，使所有线程按统一顺序获取资源。

**`lock_order.c` 完整代码**

```c
// OSTEP, chapter 32, section 32.3 (lock_order.c).
#include <stdio.h>
#include <unistd.h>
#include "common_threads.h"

pthread_mutex_t L1 = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t L2 = PTHREAD_MUTEX_INITIALIZER;

void *thread1(void *arg) {
    Pthread_mutex_lock(&L1);
    printf("T1: acquired L1, waiting for L2\n");
    fflush(stdout);
    sleep(1);
    Pthread_mutex_lock(&L2);
    printf("T1: acquired both L1 and L2\n");
    Pthread_mutex_unlock(&L2);
    Pthread_mutex_unlock(&L1);
    return NULL;
}

void *thread2(void *arg) {
    Pthread_mutex_lock(&L1);
    printf("T2: acquired L1, waiting for L2\n");
    fflush(stdout);
    sleep(1);
    Pthread_mutex_lock(&L2);
    printf("T2: acquired both L1 and L2\n");
    Pthread_mutex_unlock(&L2);
    Pthread_mutex_unlock(&L1);
    return NULL;
}

int main(void) {
    pthread_t p1, p2;
    printf("main: begin\n");
    fflush(stdout);
    Pthread_create(&p1, NULL, thread1, NULL);
    Pthread_create(&p2, NULL, thread2, NULL);
    Pthread_join(p1, NULL);
    Pthread_join(p2, NULL);
    printf("main: done\n");
    return 0;
}
```

**代码讲解**

> **统一为 `L1 → L2` 的获取顺序**
>
> ```c
> void *thread2(void *arg) {
>     Pthread_mutex_lock(&L1);
>     printf("T2: acquired L1, waiting for L2\n");
>     fflush(stdout);
>     sleep(1);
>     Pthread_mutex_lock(&L2);
>     printf("T2: acquired both L1 and L2\n");
>     Pthread_mutex_unlock(&L2);
>     Pthread_mutex_unlock(&L1);
>     return NULL;
> }
> ```
>
> `thread2` 与 `thread1` 一样先申请 `L1`。当其中一个线程拿到 `L1` 并进入 `sleep(1)` 时，另一个线程在 `Pthread_mutex_lock(&L1)` 处等待，但尚未持有 `L2`。因此持锁线程醒来后可以顺利拿到 `L2`、完成任务并释放两把锁，另一个线程随后继续执行。整个过程耗时约 2 秒。

逐行阅读后，使用 `diff` 对照两份源码，确认本次修改仅改变了 `thread2` 的加锁与解锁顺序，并未删去 `sleep(1)`。

```bash
diff -u deadlock.c lock_order.c
```

**记录 B（固定锁序验证）**　运行前先填写预测，再编译并以 `timeout 5s` 运行**两次**，每次运行后紧跟 `echo $?` 记录实际结果。

| `T1` 获取顺序 | `T2` 获取顺序 | 预计是否出现 `main: done` | 预计 `timeout 5s` 后的 `$?` |
| :--- | :--- | :--- | :--- |
| `L1` → `L2` | `L1` → `L2` | 是。两个线程顺序相同，先拿到 `L1` 的线程会顺利拿到 `L2` 并释放两把锁，另一个线程随后继续 | `0` |

```bash
gcc -Wall -pthread lock_order.c -o lock_order
```

```bash
echo $?
```

```bash
timeout 5s ./lock_order
```

```bash
echo $?
```

| 运行次数 | 先拿到 `L1` 的线程 | 两线程是否均按 `L1 → L2` 获取 | `acquired both` 出现行数 | 是否出现 `main: done` | 退出状态（`$?`） |
| :--- | :--- | :--- | :--- | :--- | :--- |
| 第一次 | `T1` | 是 | 2 | 是 | `0` |
| 第二次 | `T2` | 是 | 2 | 是 | `0` |

两次运行中“谁先拿到 `L1`”不同（第一次 `T1`、第二次 `T2`），终端上两行 `acquired both` 的先后顺序也随之不同，这正是正常的线程调度差异。但两个线程的加锁顺序始终是 `L1 → L2`：先获得 `L1` 的线程持锁走完 `L1 → L2`、打印 `acquired both` 并释放两把锁，另一个线程才从 `Pthread_mutex_lock(&L1)` 处返回并重复同一过程，全程耗时约 2 秒（两个 `sleep(1)` 串行），远小于 `timeout 5s`，因此都能输出 `main: done` 且 `$?` 为 `0`。

### 步骤 4：推演安全状态与资源请求试分配

本步为纸面资源分配模型推演（银行家算法），不依赖程序运行。系统有两类资源，当前可用资源向量 `Available = (1, 1)`，各进程已分配资源 `Allocation` 与最大需求 `Max` 如下表所示。比较向量大小时，**两类资源必须逐维分别比较**，不能仅比较总数之和。

**记录 C（安全序列与请求试分配推演）**　第一部分先补全各进程的 `Need = Max − Allocation`：

| 进程 | `Allocation` | `Max` | `Need = Max − Allocation` |
| :--- | :--- | :--- | :--- |
| `P0` | `(1, 0)` | `(3, 2)` | `(2, 2)` |
| `P1` | `(1, 1)` | `(2, 2)` | `(1, 1)` |
| `P2` | `(1, 1)` | `(4, 2)` | `(3, 1)` |

令工作向量初始值 `Work = Available = (1, 1)`。每轮选择一个尚未完成且满足 `Need ≤ Work` 的进程，假设它完成后归还全部已分配资源，令 `Work = Work + Allocation`。填写一条完整的安全序列：

| 轮次 | 选择进程 | 选择前 `Work` | 满足 `Need ≤ Work` 的核对 | 完成后 `Work` |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `P1` | `(1, 1)` | `P1` 的 `Need = (1, 1) ≤ (1, 1)`，逐维 1 ≤ 1、1 ≤ 1 成立；`P0` 的 `(2, 2)` 因 2 > 1 不成立，`P2` 的 `(3, 1)` 因 3 > 1 不成立，本轮只能选 `P1` | `(1, 1) + (1, 1) = (2, 2)` |
| 2 | `P0` | `(2, 2)` | `P0` 的 `Need = (2, 2) ≤ (2, 2)`，逐维 2 ≤ 2、2 ≤ 2 成立；`P2` 的 `(3, 1)` 因 3 > 2 仍不成立 | `(2, 2) + (1, 0) = (3, 2)` |
| 3 | `P2` | `(3, 2)` | `P2` 的 `Need = (3, 1) ≤ (3, 2)`，逐维 3 ≤ 3、1 ≤ 2 成立，此时仅剩 `P2` | `(3, 2) + (1, 1) = (4, 3)` |

| 当前状态是否安全 | 安全序列 | 该序列是否就是实际 CPU 调度顺序（是/否及简短理由） |
| :--- | :--- | :--- |
| 安全 | `P1 → P0 → P2` | 否。安全序列只是“存在某一种让所有进程依次拿到所需资源并顺利结束的假想顺序”，它是银行家算法对当前资源分配可行性的检验结论；实际执行顺序由进程调度与各进程真实发出请求的时机决定，进程也不是一次领满 `Need` 后立即归还，而是边申请边执行、可以任意交错，只要每次请求不超过自己声明的 `Need`，系统就始终停留在安全状态。 |

第二部分为新请求试分配对照：回到初始状态 `Available = (1, 1)`，此时进程 `P2` 发出新的资源请求 `Request = (1, 0)`。按银行家算法依次核对下表各项：

| 检查项 | 计算过程与结论 |
| :--- | :--- |
| `Request ≤ P2` 原 `Need` 是否成立 | `Request = (1, 0)`，原 `Need(P2) = (3, 1)`。逐维比较：1 ≤ 3、0 ≤ 1，**成立**。说明请求没有超出 `P2` 事先声明的最大需求，`Max` 声明依然有效。 |
| `Request ≤ Available` 是否成立 | `Available = (1, 1)`。逐维比较：1 ≤ 1、0 ≤ 1，**成立**。说明现有空闲资源此刻确实拿得出来，第一道“资源够不够”的检查通过。 |
| 试分配后的 `Available'` | `Available' = (1, 1) − (1, 0) = (0, 1)`：第一类资源被借走 1 个后变为 0，第二类资源未动。 |
| 试分配后 `P2` 的 `Allocation'` 与 `Need'` | `Allocation'(P2) = (1, 1) + (1, 0) = (2, 1)`；`Need'(P2) = Max − Allocation' = (4, 2) − (2, 1) = (2, 1)`（也等于原 `Need (3, 1) − Request (1, 0)`）。 |
| 以 `Work' = Available'` 检查，是否存在任意进程满足 `Need ≤ Work'` | `Work' = (0, 1)`。`P0` 需 `(2, 2)`：2 > 0，不满足；`P1` 需 `(1, 1)`：1 > 0，不满足；`P2` 需 `(2, 1)`：2 > 0，不满足。三类进程的第一维需求都大于 0，而第一类资源已无空闲，**没有任何进程能满足 `Need ≤ Work'`**，找不到一个可完成的进程，安全性检查在第一轮即卡住。 |
| 避免算法应批准分配还是撤回试分配 | **撤回试分配**。因为试分配后系统进入不安全状态（不存在安全序列），银行家算法要求把 `Available`、`P2` 的 `Allocation` 与 `Need` 全部恢复为试分配前的值，本次请求被拒绝，`P2` 只能等待其它进程释放资源后重新申请。 |

### 步骤 5：按锁地址强制锁顺序

**程序功能。** 在实际代码中，多个线程可能调用同一个公共函数（如 OSTEP §32.3 中的 `do_something(m1, m2)`），并按相反顺序传入两把锁（`T1` 传入 `&L1, &L2`，`T2` 传入 `&L2, &L1`）。此时函数无法靠变量名硬编码顺序。`lock_addr.c` 采用 OSTEP 课本中“按锁地址强制锁顺序”的方法，通过比较指针地址 `m1 > m2`，使两个线程始终按“地址从高到低”的同一全局顺序加锁。

**`lock_addr.c` 完整代码**

```c
// OSTEP, chapter 32, section 32.3, "Enforce Lock Ordering by Lock Address" (lock_addr.c).
#include <stdio.h>
#include <unistd.h>
#include "common_threads.h"

pthread_mutex_t L1 = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t L2 = PTHREAD_MUTEX_INITIALIZER;

const char *lock_name(pthread_mutex_t *m) {
    if (m == &L1) {
        return "L1";
    }
    return "L2";
}

void do_something(const char *who, pthread_mutex_t *m1, pthread_mutex_t *m2) {
    if (m1 > m2) { // grab in high-to-low address order
        Pthread_mutex_lock(m1);
        printf("%s: acquired %s (%p), waiting for %s (%p)\n",
               who, lock_name(m1), (void *)m1, lock_name(m2), (void *)m2);
        fflush(stdout);
        sleep(1);
        Pthread_mutex_lock(m2);
        printf("%s: acquired both %s and %s\n", who, lock_name(m1), lock_name(m2));
        Pthread_mutex_unlock(m2);
        Pthread_mutex_unlock(m1);
    } else {
        Pthread_mutex_lock(m2);
        printf("%s: acquired %s (%p), waiting for %s (%p)\n",
               who, lock_name(m2), (void *)m2, lock_name(m1), (void *)m1);
        fflush(stdout);
        sleep(1);
        Pthread_mutex_lock(m1);
        printf("%s: acquired both %s and %s\n", who, lock_name(m2), lock_name(m1));
        Pthread_mutex_unlock(m1);
        Pthread_mutex_unlock(m2);
    }
}

void *thread1(void *arg) {
    do_something("T1", &L1, &L2);
    return NULL;
}

void *thread2(void *arg) {
    do_something("T2", &L2, &L1);
    return NULL;
}

int main(void) {
    pthread_t p1, p2;
    printf("main: begin (&L1 = %p, &L2 = %p)\n", (void *)&L1, (void *)&L2);
    fflush(stdout);
    Pthread_create(&p1, NULL, thread1, NULL);
    Pthread_create(&p2, NULL, thread2, NULL);
    Pthread_join(p1, NULL);
    Pthread_join(p2, NULL);
    printf("main: done\n");
    return 0;
}
```

**代码讲解**

> **按指针地址从高到低加锁**
>
> ```c
> if (m1 > m2) { // grab in high-to-low address order
>     Pthread_mutex_lock(m1);
>     ...
>     Pthread_mutex_lock(m2);
> } else {
>     Pthread_mutex_lock(m2);
>     ...
>     Pthread_mutex_lock(m1);
> }
> ```
>
> 当 `m1 > m2` 为真时先锁 `m1` 再锁 `m2`，否则先锁 `m2` 再锁 `m1`。无论调用方以何种参数顺序传入两把不同的锁，函数内部都只会先锁定地址较大的那把锁。

> **两个线程以相反顺序传入锁指针**
>
> ```c
> void *thread1(void *arg) {
>     do_something("T1", &L1, &L2);
>     return NULL;
> }
>
> void *thread2(void *arg) {
>     do_something("T2", &L2, &L1);
>     return NULL;
> }
> ```
>
> `T1` 和 `T2` 分别以 `(&L1, &L2)` 与 `(&L2, &L1)` 调用 `do_something`。主线程先打印 `&L1` 与 `&L2` 的实际虚拟地址，便于对照观察两个线程最终优先获取的是哪一把锁。

**记录 D（按锁地址排序验证）**　运行前先根据代码填写参数顺序与预期规则，再编译并以 `timeout 5s` 运行**两次**，逐次记录地址与实际加锁顺序。

| `T1` 传入的参数顺序 | `T2` 传入的参数顺序 | 按 `if (m1 > m2)` 规则优先获取地址较大还是较小的锁 | 预计 `timeout 5s` 后的 `$?` |
| :--- | :--- | :--- | :--- |
| `(&L1, &L2)` | `(&L2, &L1)` | 地址**较大**的锁。`T1` 的 `m1 < m2` 走 `else` 分支先锁 `m2`，`T2` 的 `m1 > m2` 走 `if` 分支先锁 `m1`，两条路径最终都先锁同一个地址较大的锁 | `0` |

```bash
gcc -Wall -pthread lock_addr.c -o lock_addr
```

```bash
echo $?
```

```bash
timeout 5s ./lock_addr
```

```bash
echo $?
```

| 运行次数 | `&L1` 地址 | `&L2` 地址 | 地址较大的锁（`L1` 或 `L2`） | `T1` 先获取的锁 | `T2` 先获取的锁 | 是否出现 `main: done` | 退出状态（`$?`） |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| 第一次 | `0x55d3a7c4b040` | `0x55d3a7c4b068` | `L2` | `L2` | `L2` | 是 | `0` |
| 第二次 | `0x5618c2f0d040` | `0x5618c2f0d068` | `L2` | `L2` | `L2` | 是 | `0` |

两次运行的主线程打印的基址不同（可执行文件为 PIE 且内核开启 ASLR，每次加载基址随机），但 `L2` 声明在 `L1` 之后、二者在数据段中相邻，`&L2 − &L1 = 0x28`（`sizeof(pthread_mutex_t) = 40`），因此两次运行都是 `&L2 > &L1`，地址较大的锁恒为 `L2`。`T1` 以 `(&L1, &L2)` 调用时 `m1 < m2`，走 `else` 分支先锁 `m2`；`T2` 以 `(&L2, &L1)` 调用时 `m1 > m2`，走 `if` 分支先锁 `m1`——两条路径都先取 `L2`。终端打印的顺序两次不同（第一次 `T1` 先、第二次 `T2` 先），只是线程调度先后的差异，加锁顺序没有改变，两个线程都输出了 `acquired both`、`main: done`，`$?` 为 `0`。

### 步骤 6：实验结果分析

1. 结合记录 A 与 OSTEP Fig 32.7，说明 `deadlock.c` 为什么在获取第二把锁之前双方都无法走到解锁语句；解释 `timeout` 返回 `124` 与 `0` 分别表示什么，并举出一个“超过 3 秒未退出但并非死锁”的正常场景，说明为何不能仅凭超时断定发生死锁。
2. 结合 `diff -u deadlock.c lock_order.c` 与记录 B、D，说明统一锁序破坏了四个必要条件中的哪一个、为何严格单调的顺序无法形成环路；进一步说明 `lock_addr.c` 在 `T1`、`T2` 反向传参时仍能正常结束的原因，以及 OSTEP 注明该写法假设 `m1 != m2` 的原因（若将同一把锁同时传给 `m1` 和 `m2` 会发生什么）。
3. 结合记录 C，说明为何 `P2` 申请 `(1, 0)` 满足“不超过现有空闲资源 `Available`”，避免算法仍决定撤回试分配；辨析“处于不安全状态”与“当前已经死锁”是否为同一概念。

| 题号 | 分析与依据 |
| :--- | :--- |
| 1　死锁条件与超时边界 | **为何双方都走不到解锁语句。** 两个函数里唯一的 `Pthread_mutex_unlock` 都写在第二次 `Pthread_mutex_lock` **之后**，而 `pthread_mutex_lock` 是阻塞式接口：锁被占用时调用线程一直睡眠，既没有超时也不会返回。`T1` 持 `L1` 申请 `L2`，`T2` 持 `L2` 申请 `L1`，各自需要的锁恰好握在对方手里——`T1` 要前进必须等 `T2` 释放 `L2`，而 `T2` 要释放 `L2` 又必须先拿到 `L1`，只能等 `T1` 释放 `L1`，于是形成 OSTEP Fig 32.7 中 `T1 → L2 → T2 → L1 → T1` 的依赖环。环上没有任何线程能推进，解锁语句永远不可达，`Pthread_join` 也无法返回，因此 `main: done` 不会输出；实测中两条日志都只打印到“拿到第一把锁”就停住，正与该环对应。<br>**`124` 与 `0` 的含义。** `timeout 时长 命令` 启动子进程后等待它自行结束：若程序在限时内正常退出，`timeout` 原样返回程序自己的退出状态（本例编译和 `lock_order`/`lock_addr` 正常运行为 `0`）；若计时到点仍未结束，`timeout` 向它发送 `SIGTERM` 强制终止，并以自己约定的状态 `124` 报告“命令被超时终止”。所以 `124` 表达的只是“3 秒内我没等到它结束”，并不说明原因。<br>**超过 3 秒但并非死锁的正常场景。** 例如把 `sleep(1)` 改成 `sleep(3)`：两个线程按同一锁序串行执行约需 6 秒，`timeout 3s` 同样返回 `124`，但程序逻辑完全正确；再如大规模累加计算、从网络下载文件、读取很大的磁盘文件，3 秒只够完成一部分，进程仍在占用 CPU 或等待 I/O。这类情形的共同点是“有进展”，只是慢于限时。<br>**为何不能仅凭超时断定死锁。** 超时只证明“限时内没结束”，把“慢”和“互相等待”混为一谈就会误判。可靠的做法是找证据：日志是否恰好停在“已持有 A、正在申请 B”且两个线程互为对方的等待者；用 `ps -o pid,stat,time -L <pid>` 看各线程累计 CPU 时间是否停止增长（死锁时停留在睡眠态且 CPU 时间不再增加）；再用 `gdb -p <pid>` 加 `thread apply all bt`（或 `pstack`）查看是否所有线程都阻塞在 `__lll_lock_wait`/`futex` 上。只有“环上每个线程都在等对方持有的资源、且环外没有可推进的线程”才判定为死锁。 |
| 2　固定锁序与地址锁序 | **`diff` 结果说明只改了一件事。** `diff -u deadlock.c lock_order.c` 只有两处差异：文件头注释，以及 `thread2` 的加锁/解锁块——`Pthread_mutex_lock(&L2)` 改成 `Pthread_mutex_lock(&L1)`、两处 `printf` 中的锁名互换、末尾两条 `Pthread_mutex_unlock` 顺序对调；`sleep(1)`、`fflush(stdout)` 与 `thread1` 一字未动。也就是说修复仅把 `T2` 的获取顺序调成与 `T1` 相同的 `L1 → L2`。<br>**破坏的是哪个必要条件。** 破坏的是**循环等待**。另外三个条件依然成立：锁仍互斥；线程仍“持有一把再申请另一把”（占有并等待）；`pthread_mutex_lock` 仍不可抢占。但由于全体线程对资源的申请顺序被统一，等待关系不再成环，这一必要条件消失，死锁便不会发生。<br>**为何严格单调的顺序无法成环。** 给所有锁规定一个全序（本例 `L1 < L2`），规定任何线程只能按递增顺序获取。设存在等待环 `T1 → T2 → … → Tk → T1`，环上每条边表示 `Ti` 持有某锁 `l_a` 并等待 `Tj` 持有的 `l_b`；`Tj` 必须先持有 `l_b` 才能再申请 `l_a`，按递增规则必有 `l_b < l_a`，即沿环行走锁地址严格递增。走完整圈回到起点得到 `l_a < l_a`，矛盾，因此只要共享同一全序，环在结构上不可能出现。记录 B 的实测印证了这一点：两次运行中先拿到 `L1` 的线程不同（第一次 `T1`、第二次 `T2`），但都由它独自走完 `L1 → L2` 并释放，另一线程随后才被唤醒，`acquired both` 各出现两行，`main: done` 与 `$? = 0` 均符合预期，总耗时约 2 秒，`timeout 5s` 绰绰有余。<br>**`lock_addr.c` 在反向传参时为何仍正常结束。** 因为顺序的“归一化”发生在函数内部：`do_something` 不看调用方给的先后，而是先比较 `m1 > m2`，总是先锁地址较大的锁、再锁较小的锁。本例 `&L2 > &L1`，`T1` 以 `(&L1, &L2)` 调用时 `m1 < m2` 走 `else` 分支先锁 `m2`（即 `L2`），`T2` 以 `(&L2, &L1)` 调用时 `m1 > m2` 走 `if` 分支先锁 `m1`（也是 `L2`）——两条调用路径收敛到同一个“地址从高到低”的全局顺序，等价于 `lock_order.c` 的固定锁序，故不成环。记录 D 的两次运行都打印 `acquired L2 (…b068), waiting for L1 (…b040)`，两线程都先取 `L2`，随后都拿到 `L1` 并输出 `acquired both`、`main: done`、`$? = 0`。同一进程内两把不同的锁地址必然可比，所以该规则对任意传参顺序都唯一确定同一个次序。<br>**为何 OSTEP 注明该写法假设 `m1 != m2`。** 若把同一把锁同时传给两个参数，`m1 > m2` 为假（两指针相等），函数走 `else` 分支：先 `Pthread_mutex_lock(m2)` 成功，紧接着 `Pthread_mutex_lock(m1)` 其实是对**同一把已被自己持有**的锁再次加锁。默认互斥锁类型为 `PTHREAD_MUTEX_NORMAL`（非递归），重复加锁属于未定义行为：最常见的结果是同一线程永久阻塞在自己的锁上（自死锁），`timeout` 只能返回 `124`；若锁被初始化为 `PTHREAD_MUTEX_ERRORCHECK`，该调用会返回 `EDEADLK`，而 `common_threads.h` 的 `Pthread_mutex_lock` 宏用 `assert(... == 0)` 包装，断言失败直接 `abort`。两种后果都不是期望行为，所以这个技巧只适用于两把不同的锁——本质上是要求调用方保证参与比较的两个地址确实不同。 |
| 3　安全状态与不安全状态 | **为何 `Request ≤ Available` 成立仍要撤回。** 银行家算法对请求分三道关：(1) `Request ≤ Need`，不超过声明的最大需求，保证 `Max` 声明与已分配量自洽，本例 `(1, 0) ≤ (3, 1)` 成立；(2) `Request ≤ Available`，此刻确实拿得出这些空闲资源，本例 `(1, 0) ≤ (1, 1)` 也成立——但通过这一关只说明“允许试分配”，不等于“可以批准”；(3) 试分配后的安全性检查，这才是决定性的一关。按 (1)(2) 把资源借给 `P2` 后得到 `Available' = (0, 1)`、`Allocation'(P2) = (2, 1)`、`Need'(P2) = (2, 1)`。以 `Work' = (0, 1)` 扫描：`P0` 需 `(2, 2)`、`P1` 需 `(1, 1)`、`P2` 需 `(2, 1)`，三者第一维需求都大于 0，而第一类资源已无空闲，没有任何进程满足 `Need ≤ Work'`，第一轮就找不到可完成者，安全序列不存在，试分配后的状态不安全。于是按算法规定回滚：恢复 `Available = (1, 1)` 以及 `P2` 原来的 `Allocation`、`Need`，本次请求被拒绝，`P2` 等待其它进程释放资源后重新申请。可见“能被满足”只是必要条件：`(1, 0)` 恰好抽走了最后 1 个第一类资源，立刻让系统失去安全的分配顺序。对照记录 C 第一部分，原状态本身安全（`P1 → P0 → P2` 可依次完成），正是这次请求把系统推向不安全，算法因此必须拒绝它。<br>**“不安全”与“已死锁”不是同一概念。** 安全状态指“存在至少一个安全序列，能保证所有进程在有限时间内完成”，它是对未来的保证，也是充分条件——安全状态一定不会死锁。不安全状态只说明“找不到这样的序列”，即**存在**某种请求顺序会导致死锁，并不说明死锁**已经**发生：可能此后没有进程再提出危险请求、可能有进程提前结束并归还资源，系统仍能顺利推进。而“已死锁”是**当下已经发生**的事实：一组进程各自持有资源、互相等待对方释放，无外部干预就不能推进，对应本例 `deadlock.c` 中两个线程都停在第二次 `pthread_mutex_lock` 上的情形。以记录 C 为例，若批准 `P2` 的 `(1, 0)`，系统进入不安全状态；但只要此后 `P0`、`P1` 不再提出新的资源请求，或其中某个进程按自身逻辑结束后归还 `Allocation`，`P2` 仍可能拿到 `(2, 1)` 完成——即“不安全但未死锁”。因此不安全状态是一个**警告**（算法据此拒绝请求），死锁是**已经发生的事故**（只能靠超时、栈回溯等手段观测）。 |

### 步骤 7：保存截图

- `imgs/lab9_deadlock.png`：保留 `timeout 3s ./deadlock`（含 `echo $?`）以及 `diff -u deadlock.c lock_order.c` 的命令与完整输出，对应记录 A。
- `imgs/lab9_ordered.png`：保留两次 `timeout 5s ./lock_order`（含 `echo $?`）与两次 `timeout 5s ./lock_addr`（含 `echo $?`）的命令与完整输出，对应记录 B、D。输出超出一屏时，可分段截取并拼接，须保留各条命令及其对应输出。

将本人实验环境的终端截图保存为 PNG，置于报告同级的 `imgs` 目录，并在 Markdown 预览中检查图像是否完整、清晰。

![死锁演示与锁序代码对比](imgs/lab9_deadlock.png)

![固定锁序与按地址锁序运行结果](imgs/lab9_ordered.png)

## 三、故障排查

- **GCC 提示找不到 `common_threads.h`。** 在 Ubuntu 执行步骤 1 的 `ls -l`，确认头文件与三个 C 文件位于同一目录。
- **直接运行 `./deadlock` 漏写 `timeout` 导致终端卡住。** 按 `Ctrl+C` 终止该演示进程，再改用 `timeout 3s ./deadlock` 重新运行，不要通过强制关闭虚拟机处理。
- **`timeout` 退出状态为 `127` 或 `126`。** 表示找不到可执行文件或缺少执行权限，应检查当前目录、`gcc` 编译后的 `echo $?` 及命令拼写；这不是死锁证据。
- **提示 `timeout: command not found`。** 通常是在 macOS 本机终端而非 Ubuntu 虚拟机中执行所致，请回到 Ubuntu 终端完成全部编译与运行。
- **`lock_order` 或 `lock_addr` 两次运行中 `T1` 和 `T2` 的先后顺序不同。** 属于正常的线程调度差异。只要两个线程都遵循同一锁序、输出 `main: done` 且退出状态为 `0`，即符合预期。
- **`lock_order` 或 `lock_addr` 意外超时返回 `124`。** 检查是否改动了源码中的加锁顺序；若虚拟机负载过高导致运行超过 5 秒，可将时限适当放宽至 `10s` 重新核对。

## 四、选读：其他死锁预防策略与单实例等待图的边界

除通过锁排序破坏**循环等待**外，OSTEP §32.3 还讨论了针对另外两个必要条件的预防代码模式：

- **破坏占有并等待（使用全局 `prevention` 锁）。** 在获取 `L1`、`L2` 前先获取一把全局互斥锁 `prevention`，使申请多把锁的过程整体原子化，拿到全部锁后再释放 `prevention`。这种方式虽然允许不同线程以不同顺序锁 `L1`、`L2`，但会显著降低并发度，且要求在进入临界区前预知所有要获取的锁，不利于模块化封装。
- **破坏不可抢占（使用 `pthread_mutex_trylock` 与活锁问题）。** 若线程在持有 `L1` 后调用 `pthread_mutex_trylock(&L2)` 返回非零（表示获取失败），则主动释放 `L1` 并跳回起点重试：

  ```c
  top:
      pthread_mutex_lock(&L1);
      if (pthread_mutex_trylock(&L2) != 0) {
          pthread_mutex_unlock(&L1);
          goto top;
      }
  ```

  该方法可以避免死锁，但当两个线程步调一致地反复“加第一把锁 → 尝试第二把失败 → 解锁重试”时，可能出现**活锁（livelock）**——线程都在运行却无法推进；工程中通常在重试前加入随机退避延迟以打破同步。

此外，单实例资源（如本实验的互斥锁 `L1`、`L2`）的等待图中“存在环路”是死锁的充要条件；但对于**多实例资源**，环路只是必要而非充分条件。例如某类资源 `R` 有两个实例、资源 `S` 有一个实例：`P0` 持一个 `R` 等 `S`，`P1` 持 `S` 等一个 `R`，`P2` 持另一个 `R` 且无需其他资源即可独立完成。虽然 `P0` 与 `P1` 形成等待环，但 `P2` 完成后会归还一个 `R` 实例，使 `P1` 获得 `R` 并释放 `S`，随后 `P0` 也能继续完成。同时，OSTEP §32.2 指出，真实系统中的并发缺陷有很大比例属于**非死锁缺陷**（如原子性违反与顺序违反）。本节供课堂讨论，不要求编写代码或提交截图。

## 五、提交要求

提交目录包含以下三个文件：

```text
学号姓名/
└── Lab9/
    ├── Lab9.md
    └── imgs/
        ├── lab9_deadlock.png
        └── lab9_ordered.png
```

提交前核对：

- 记录 A 至 D 的预测、手算、实测与说明均已填写，三道分析题均已作答。
- 记录 A、B、D 的实测数据与本人运行截图一致；记录 C 按给定资源表手算。
- 图片在 Markdown 预览中显示正常。
- 报告保留模板正文、填写项与图片引用。
- 源码与可执行文件留在 Ubuntu 实验目录，不提交。

在本机仓库根目录检查工作区变更：

```bash
git status --short
```

按照仓库 README 暂存本人文件后，检查暂存范围：

```bash
git diff --cached --name-only
```

按照 README 同步上游后，检查本分支相对教师版本的改动：

```bash
git diff --name-status upstream/main
```

本次提交范围应限定为本人 Lab9 的上述三个文件。其他作业或越界修改按 README 处理，已经提交的历史作业应保留。PR 标题为：

```text
[学号姓名]Lab9作业提交
```

右方括号与 Lab9 之间不含空格，其余流程按仓库根目录 README 执行。

## 六、截止时间

**北京时间 2026 年 12 月 14 日 24:00（即 12 月 15 日 00:00）。**

提交时间以 GitHub 记录的最后一次向 PR 推送的时间为准。本次作业满分 10 分，迟交分档及 48 小时修正期的适用条件见仓库根目录 README 第 4 节。
