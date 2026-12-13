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
| 先 `L1` / 后 `L2` | 先 `L2` / 后 `L1` | 不能（会发生死锁并持续阻塞） | `124`（超时被强制终止） |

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
| `T1: acquired L1, waiting for L2` | `T2: acquired L2, waiting for L1` | 否（均未出现） | `124` |

对照 OSTEP Fig 32.7（死锁依赖图），填写下表描述两个线程之间的循环等待关系，并在随后的表格中填入四个死锁必要条件在本例中的具体证据：

| 线程 | 已持有的锁（Holds） | 正在请求的锁（Wants） | 等待释放该锁的线程 |
| :--- | :--- | :--- | :--- |
| `T1` | `L1` | `L2` | `T2` |
| `T2` | `L2` | `L1` | `T1` |

| 必要条件 | 在 `deadlock.c` 中的具体证据 |
| :--- | :--- |
| 互斥（Mutual exclusion） | `L1` 与 `L2` 为 `pthread_mutex_t` 互斥锁，同一时刻每把锁最多只能被一个线程持有（`T1` 持有 `L1` 时 `T2` 无法同时持有 `L1`，反之亦然） |
| 占有并等待（Hold-and-wait） | `T1` 在已持有 `L1` 时调用 `Pthread_mutex_lock(&L2)` 阻塞等待；`T2` 在已持有 `L2` 时调用 `Pthread_mutex_lock(&L1)` 阻塞等待，且均未释放已持有的锁 |
| 不可抢占（No preemption） | 互斥锁一旦被某线程获得，不能被其他线程或系统强行剥夺，只能由持锁线程自行调用 `Pthread_mutex_unlock` 释放（解锁代码位于获取第二把锁之后） |
| 循环等待（Circular wait） | `T1` 持有 `L1` 并等待 `T2` 释放 `L2`，`T2` 持有 `L2` 并等待 `T1` 释放 `L1`，构成 `T1 → L2 → T2 → L1 → T1` 的闭合等待环路 |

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
| 先 `L1` 后 `L2` | 先 `L1` 后 `L2` | 是（约 2 秒正常结束） | `0` |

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
| 第一次 | `T1` | 是 | `2` | 是 | `0` |
| 第二次 | `T1` | 是 | `2` | 是 | `0` |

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
| 1 | `P1` | `(1, 1)` | `(1, 1) ≤ (1, 1)`（两维均满足） | `(1, 1) + (1, 1) = (2, 2)` |
| 2 | `P0` | `(2, 2)` | `(2, 2) ≤ (2, 2)`（两维均满足） | `(2, 2) + (1, 0) = (3, 2)` |
| 3 | `P2` | `(3, 2)` | `(3, 1) ≤ (3, 2)`（`3 ≤ 3` 且 `1 ≤ 2`） | `(3, 2) + (1, 1) = (4, 3)` |

| 当前状态是否安全 | 安全序列 | 该序列是否就是实际 CPU 调度顺序（是/否及简短理由） |
| :--- | :--- | :--- |
| 安全 | `P1 → P0 → P2` | 否；安全序列只是“存在性证明”，说明至少存在一种不会发生死锁的资源推进顺序，实际 CPU 调度仍按就绪队列与调度策略交错运行各进程（只要后续分配不落入不安全状态即可）。 |

第二部分为新请求试分配对照：回到初始状态 `Available = (1, 1)`，此时进程 `P2` 发出新的资源请求 `Request = (1, 0)`。按银行家算法依次核对下表各项：

| 检查项 | 计算过程与结论 |
| :--- | :--- |
| `Request ≤ P2` 原 `Need` 是否成立 | 成立；`(1, 0) ≤ (3, 1)`（第一维 `1 ≤ 3`，第二维 `0 ≤ 1`） |
| `Request ≤ Available` 是否成立 | 成立；`(1, 0) ≤ (1, 1)`（第一维 `1 ≤ 1`，第二维 `0 ≤ 1`） |
| 试分配后的 `Available'` | `(1, 1) − (1, 0) = (0, 1)` |
| 试分配后 `P2` 的 `Allocation'` 与 `Need'` | `Allocation' = (1, 1) + (1, 0) = (2, 1)`；`Need' = (3, 1) − (1, 0) = (2, 1)` |
| 以 `Work' = Available'` 检查，是否存在任意进程满足 `Need ≤ Work'` | 不存在；`Work' = (0, 1)`，第一类资源可用为 `0`，而 `P0` 需 `(2, 2)`、`P1` 需 `(1, 1)`、`P2` 需 `(2, 1)`，逐维比较第一维均不满足（均大于 `0`） |
| 避免算法应批准分配还是撤回试分配 | 撤回试分配（拒绝/推迟 `P2` 本次请求，令其等待，维持 `Available = (1, 1)`） |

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
| `(&L1, &L2)` | `(&L2, &L1)` | 优先获取地址较大的锁（从高地址到低地址） | `0` |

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
| 第一次 | `0x5ef3f23bc040` | `0x5ef3f23bc080` | `L2` | `L2` | `L2` | 是 | `0` |
| 第二次 | `0x5561f6d5b040` | `0x5561f6d5b080` | `L2` | `L2` | `L2` | 是 | `0` |

### 步骤 6：实验结果分析

1. 结合记录 A 与 OSTEP Fig 32.7，说明 `deadlock.c` 为什么在获取第二把锁之前双方都无法走到解锁语句；解释 `timeout` 返回 `124` 与 `0` 分别表示什么，并举出一个“超过 3 秒未退出但并非死锁”的正常场景，说明为何不能仅凭超时断定发生死锁。
2. 结合 `diff -u deadlock.c lock_order.c` 与记录 B、D，说明统一锁序破坏了四个必要条件中的哪一个、为何严格单调的顺序无法形成环路；进一步说明 `lock_addr.c` 在 `T1`、`T2` 反向传参时仍能正常结束的原因，以及 OSTEP 注明该写法假设 `m1 != m2` 的原因（若将同一把锁同时传给 `m1` 和 `m2` 会发生什么）。
3. 结合记录 C，说明为何 `P2` 申请 `(1, 0)` 满足“不超过现有空闲资源 `Available`”，避免算法仍决定撤回试分配；辨析“处于不安全状态”与“当前已经死锁”是否为同一概念。

| 题号 | 分析与依据 |
| :--- | :--- |
| 1　死锁条件与超时边界 | 结合记录 A 与 OSTEP Fig 32.7：`T1` 先获得 `L1` 后休眠 1 秒，`T2` 在此窗口期获得 `L2` 后也休眠 1 秒；醒来后 `T1` 在持有 `L1` 的状态下阻塞于 `Pthread_mutex_lock(&L2)`，`T2` 在持有 `L2` 的状态下阻塞于 `Pthread_mutex_lock(&L1)`。由于两线程释放锁的 `Pthread_mutex_unlock` 语句都写在获取第二把锁之后，且互斥锁满足互斥与不可抢占，双方各自占有并等待对方持有的锁，形成 `T1 → L2 → T2 → L1 → T1` 的循环等待环路，因此谁也无法走到解锁语句，主线程也一直卡在 `Pthread_join` 处，输出停留在 `main: begin` 与两行 `waiting` 日志，既无 `acquired both` 也无 `main: done`。在 `timeout` 命令下，退出状态 `124` 表示进程在规定时限（3 秒）内未结束而被 `timeout` 强制终止，而 `0` 表示程序在时限内正常返回退出。**不能仅凭超时断定发生死锁**：例如程序正常执行大规模科学计算、耗时超过 3 秒的 `sleep(10)`，或阻塞等待慢速磁盘 I/O、网络响应及外部用户输入，在 `timeout 3s` 下同样会返回 `124`，但它们并非死锁，只要给予足够时间或外部事件到达即可继续完成。 |
| 2　固定锁序与地址锁序 | 由 `diff -u deadlock.c lock_order.c` 可见，`lock_order.c` 仅将 `thread2` 的加锁顺序由“先 `L2` 后 `L1`”改为与 `thread1` 一致的“先 `L1` 后 `L2`”（并相应调整解锁顺序），未删去 `sleep(1)`。这一统一锁序直接破坏了死锁四个必要条件中的**循环等待（Circular wait）**：如果为所有锁建立严格全序（`L1 < L2`），任何线程只能在持有低序号锁之后才能申请高序号锁，等待图中的有向边只能单调指向更高序号，因而数学上不可能形成闭合环路；记录 B 两次运行中，`T1` 先拿到 `L1` 后即使休眠 1 秒，`T2` 也只能阻塞在 `L1` 上而不持有 `L2`，`T1` 醒来后顺利拿齐两把锁并释放，`T2` 随后完成，两次均输出 2 行 `acquired both` 与 `main: done`，退出状态为 `0`。在 `lock_addr.c` 中，`T1` 传入 `(&L1, &L2)`、`T2` 传入 `(&L2, &L1)`，但 `do_something` 通过 `if (m1 > m2)` 比较指针虚拟地址，统一先锁地址较大的锁再锁地址较小的锁（记录 D 两次运行中 `&L2 > &L1`，因此 `T1` 和 `T2` 均先获取 `L2` 再获取 `L1`，均正常输出 `main: done` 且 `$? = 0`），等价于用内存地址动态定义了全局全序。OSTEP 特别注明该写法假设 `m1 != m2`：若调用方将同一把锁同时传给 `m1` 和 `m2`（即 `m1 == m2`），`m1 > m2` 为假而进入 `else` 分支，线程先执行 `Pthread_mutex_lock(m2)` 锁定该锁，随后又执行 `Pthread_mutex_lock(m1)` 对同一把默认非递归的 `PTHREAD_MUTEX_INITIALIZER` 互斥锁再次加锁，导致**单个线程自身发生自死锁（self-deadlock）**。 |
| 3　安全状态与不安全状态 | 结合记录 C：初始状态 `Available = (1, 1)` 存在安全序列 `P1 → P0 → P2`，处于安全状态。当 `P2` 请求 `(1, 0)` 时，虽然满足 `Request ≤ Available`（`(1, 0) ≤ (1, 1)`）和 `Request ≤ Need`（`(1, 0) ≤ (3, 1)`），但试分配后 `Available' = (0, 1)`，第一类空闲资源降为 `0`，而此时 `P0` 的 `Need = (2, 2)`、`P1` 的 `Need = (1, 1)`、`P2` 的 `Need' = (2, 1)`，三者第一类资源需求均大于 `0`，没有任何进程满足 `Need ≤ Work'`，找不到任何安全序列，系统进入了**不安全状态**；若此后各进程按最坏情况继续申请最大需求，系统将无资源可推进，因此银行家算法必须撤回试分配、令 `P2` 等待。**“处于不安全状态”与“当前已经死锁”不是同一概念**：不安全状态意味着系统失去了“无论进程如何申请都能保证全部完成”的安全保证，存在走向死锁的风险，但只要各进程后续实际不再申请全部剩余最大需求（或提前释放部分资源），系统仍有可能不发生死锁；而已经死锁是指当前已有进程组陷入循环等待、在无外部干预下永久无法推进。 |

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
