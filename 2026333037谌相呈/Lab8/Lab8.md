# Lab8：条件变量、生产者-消费者与信号量

> **实验目标**：使用条件变量保证线程间的顺序访问，推演条件等待过程中的锁归属与状态变化，并通过条件变量版与信号量版生产者-消费者程序的对照实验说明两种同步原语的机制差异。
>
> **执行环境**：在前序实验使用的 Ubuntu 虚拟机中，通过 GCC 编译并运行仓库提供的 C 程序。
>
> **实验安排**：第 07 次课后 45 分钟用于环境准备和记录 A 至 D。结果分析、截图整理与报告提交可在课后完成。
>
> **提交材料**：实验报告 `Lab8.md` 及 `imgs` 目录下的两张运行截图。

## 一、实验文件

- `join_cv.c` 使用条件变量实现父线程等待子线程结束，用于观察顺序访问保证。
- `pc_cv.c` 使用双条件变量、互斥锁与环形缓冲区实现生产者-消费者协作。
- `pc_sem.c` 使用三个信号量实现相同容量的生产者-消费者协作，用于与条件变量版本对照。
- `common_threads.h` 提供创建线程、等待线程、操作互斥锁、条件变量与信号量的宏。

### 阅读本实验 C 程序的新增写法

本实验在 Lab7 的线程与互斥锁基础上引入两类同步对象：条件变量与信号量。步骤 2、3、5 分别给出三个程序的完整代码。先通读代码，再结合下方引用的语句理解执行过程，完成预测后在 Ubuntu 终端编译运行。

- **条件变量（`pthread_cond_t`）。** 用于组织等待与通知的显式队列，本身不保存状态值。调用 `Pthread_cond_wait(&c, &m)` 前必须已持有互斥锁 `m`；该调用原子地释放 `m` 并使当前线程阻塞在 `c` 的等待队列中，被唤醒后在返回前重新获取 `m`。`Pthread_cond_signal(&c)` 将队列中至少一个等待线程置为就绪态，但不释放互斥锁。
- **信号量（`sem_t`）。** 内部维护整型计数器与等待队列。`Sem_init(&s, v)` 将初值设为 `v`；`Sem_wait(&s)` 将计数减 1，若结果小于 0 则阻塞等待；`Sem_post(&s)` 将计数加 1，若有线程等待则唤醒其中一个。
- **数组与取余（`buffer[MAX]` 与 `%`）。** `int buffer[MAX];` 定义长度为 `MAX` 的整数数组，下标范围为 `0` 至 `MAX - 1`。`(fill_ptr + 1) % MAX` 用取余运算让读写下标到达末尾后回到 `0`，形成环形缓冲区。

## 二、实验步骤

### 步骤 1：准备本机报告和 Ubuntu 实验目录

**本机（Windows 或 macOS）**：在本人“10 位学号＋姓名”目录中建立 `Lab8/imgs`。将 `homework/Lab8/Lab8.md` 复制到本人目录下的 `Lab8` 文件夹，在副本中填写实验记录。

**Ubuntu 终端**：创建并进入实验目录。

```bash
mkdir -p ~/os-labs/Lab8
```

```bash
cd ~/os-labs/Lab8
```

**文件传输**。使用 scp 时，在本机仓库根目录执行以下命令，将占位的用户名和 IP 地址替换为虚拟机的实际值。使用 VS Code Remote-SSH 时，连接 Ubuntu 并将这四个文件上传至 `~/os-labs/Lab8/`。

```bash
scp homework/Lab8/join_cv.c homework/Lab8/pc_cv.c homework/Lab8/pc_sem.c homework/Lab8/common_threads.h Ubuntu用户名@虚拟机IP:~/os-labs/Lab8/
```

在 **Ubuntu 终端**执行以下命令，确认四个文件均存在且大小大于 0。后续命令在该目录中逐条执行。

```bash
ls -l join_cv.c pc_cv.c pc_sem.c common_threads.h
```

### 步骤 2：使用条件变量保证线程执行的先后顺序

**程序功能。** 主线程输出开始标记并创建子线程，随后调用自行实现的 `thr_join` 等待子线程完成，最后输出结束标记。子线程输出 `child` 后调用 `thr_exit` 修改共享状态并发送通知。阅读时重点关注 `done`、`m` 和 `c` 三个共享对象各自的作用。

**`join_cv.c` 完整代码**

```c
// OSTEP, chapter 30, figure 30.3 (join_cv.c).
#include <stdio.h>
#include "common_threads.h"

int done = 0;
pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t c = PTHREAD_COND_INITIALIZER;

void thr_exit(void) {
    Pthread_mutex_lock(&m);
    done = 1;
    Pthread_cond_signal(&c);
    Pthread_mutex_unlock(&m);
}

void *child(void *arg) {
    printf("child\n");
    thr_exit();
    return NULL;
}

void thr_join(void) {
    Pthread_mutex_lock(&m);
    while (done == 0) {
        Pthread_cond_wait(&c, &m);
    }
    Pthread_mutex_unlock(&m);
}

int main(void) {
    printf("parent: begin\n");
    pthread_t p;
    Pthread_create(&p, NULL, child, NULL);
    thr_join();
    printf("parent: end\n");
    return 0;
}
```

**代码讲解**

> **声明状态变量、互斥锁与条件变量**
>
> ```c
> int done = 0;
> pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
> pthread_cond_t c = PTHREAD_COND_INITIALIZER;
> ```
>
> `done` 是表示“子线程是否已完成”的共享状态变量，初值为 `0`。`m` 是保护 `done` 的互斥锁，`c` 是条件变量。三者均定义在函数外，供主线程与子线程共同访问。

> **子线程修改状态并通知**
>
> ```c
> void thr_exit(void) {
>     Pthread_mutex_lock(&m);
>     done = 1;
>     Pthread_cond_signal(&c);
>     Pthread_mutex_unlock(&m);
> }
> ```
>
> 子线程在打印 `child` 后调用 `thr_exit`。它先获取互斥锁 `m`，将共享状态 `done` 设为 `1`，再通过 `Pthread_cond_signal(&c)` 通知可能正在等待的父线程，最后释放互斥锁 `m`。

> **父线程按条件等待子线程完成**
>
> ```c
> void thr_join(void) {
>     Pthread_mutex_lock(&m);
>     while (done == 0) {
>         Pthread_cond_wait(&c, &m);
>     }
>     Pthread_mutex_unlock(&m);
> }
> ```
>
> 父线程先获取互斥锁 `m`，随后在 `while` 循环中检查 `done == 0`。若子线程尚未完成，父线程调用 `Pthread_cond_wait(&c, &m)`，原子地释放 `m` 并进入阻塞等待；当被通知并重新获取 `m` 后，再次检查 `done == 0`。若子线程此前已完成并将 `done` 设为 `1`，则循环条件不成立，父线程不进入阻塞而直接解锁返回。

> **主线程创建子线程并按顺序输出**
>
> ```c
> int main(void) {
>     printf("parent: begin\n");
>     pthread_t p;
>     Pthread_create(&p, NULL, child, NULL);
>     thr_join();
>     printf("parent: end\n");
>     return 0;
> }
> ```
>
> 主线程先打印 `parent: begin`，创建子线程后调用 `thr_join()`。无论子线程在 `thr_join` 之前还是之后运行，`parent: end` 都在子线程打印 `child` 之后输出。

**记录 A（顺序访问验证）**　运行前写出预计的三行输出顺序，并判断若子线程先于父线程进入 `thr_join` 完成执行，父线程是否会进入 `Pthread_cond_wait`。

| 预计第一行 | 预计第二行 | 预计第三行 | 子线程先完成时父线程是否会进入 wait |
| :--- | :--- | :--- | :--- |
| `parent: begin` | `child` | `parent: end` | 否。子线程已把 `done` 置为 `1`，父线程持锁后 `while (done == 0)` 直接为假，不进入 `Pthread_cond_wait` 而立即解锁返回 |

编译程序并检查退出状态。

```bash
gcc -Wall -pthread join_cv.c -o join_cv
```

```bash
echo $?
```

退出状态为 0 后，将以下命令执行**两次**，逐次记录三行输出与程序退出状态。

```bash
./join_cv
```

```bash
echo $?
```

| 运行次数 | 第一行 | 第二行 | 第三行 | 退出状态（`$?`） |
| :--- | :--- | :--- | :--- | :--- |
| 第一次 | `parent: begin` | `child` | `parent: end` | `0` |
| 第二次 | `parent: begin` | `child` | `parent: end` | `0` |

### 步骤 3：运行双条件变量版生产者-消费者程序

**程序功能。** 生产者与消费者共享容量为 `2`（`MAX = 2`）的环形缓冲区。生产者依次放入整数 `0` 至 `5`（共 6 次），消费者取出这 6 个数并累加到 `sum`。程序使用两个条件变量 `empty` 与 `fill` 分别管理“等待空槽”的生产者和“等待数据”的消费者。

**`pc_cv.c` 完整代码**

```c
// OSTEP, chapter 30, figures 30.13 and 30.14 (pc_cv.c).
#include <stdio.h>
#include "common_threads.h"

#define MAX 2
#define LOOPS 6

int buffer[MAX];
int fill_ptr = 0;
int use_ptr = 0;
int count = 0;
int sum = 0;

pthread_cond_t empty = PTHREAD_COND_INITIALIZER;
pthread_cond_t fill = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

void put(int value) {
    buffer[fill_ptr] = value;
    fill_ptr = (fill_ptr + 1) % MAX;
    count++;
    printf("produce: %d (count = %d)\n", value, count);
}

int get(void) {
    int tmp = buffer[use_ptr];
    use_ptr = (use_ptr + 1) % MAX;
    count--;
    printf("consume: %d (count = %d)\n", tmp, count);
    return tmp;
}

void *producer(void *arg) {
    for (int i = 0; i < LOOPS; i++) {
        Pthread_mutex_lock(&mutex);
        while (count == MAX) {
            Pthread_cond_wait(&empty, &mutex);
        }
        put(i);
        Pthread_cond_signal(&fill);
        Pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

void *consumer(void *arg) {
    for (int i = 0; i < LOOPS; i++) {
        Pthread_mutex_lock(&mutex);
        while (count == 0) {
            Pthread_cond_wait(&fill, &mutex);
        }
        int tmp = get();
        sum += tmp;
        Pthread_cond_signal(&empty);
        Pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

int main(void) {
    pthread_t p, c;
    Pthread_create(&p, NULL, producer, NULL);
    Pthread_create(&c, NULL, consumer, NULL);
    Pthread_join(p, NULL);
    Pthread_join(c, NULL);
    printf("main: done (sum = %d, count = %d)\n", sum, count);
    return 0;
}
```

**代码讲解**

> **环形缓冲区与状态计数**
>
> ```c
> #define MAX 2
> #define LOOPS 6
>
> int buffer[MAX];
> int fill_ptr = 0;
> int use_ptr = 0;
> int count = 0;
> int sum = 0;
> ```
>
> `buffer[MAX]` 存放至多 2 个整数。`fill_ptr` 指向下一次写入的位置，`use_ptr` 指向下一次读取的位置，`count` 记录当前缓冲区内的有效数据个数，范围始终满足 `0 <= count <= MAX`。`sum` 累计所有被消费数据的总和。

> **两个条件变量的分工**
>
> ```c
> pthread_cond_t empty = PTHREAD_COND_INITIALIZER;
> pthread_cond_t fill = PTHREAD_COND_INITIALIZER;
> pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
> ```
>
> `empty` 用于阻塞“发现缓冲区已满、等待空槽”的生产者；`fill` 用于阻塞“发现缓冲区为空、等待数据”的消费者。将两类线程分置不同队列，可避免同类线程互相误唤醒。

> **生产路径与消费路径**
>
> ```c
> // 生产者：满时在 empty 上等待，写入后通知 fill
> Pthread_mutex_lock(&mutex);
> while (count == MAX) {
>     Pthread_cond_wait(&empty, &mutex);
> }
> put(i);
> Pthread_cond_signal(&fill);
> Pthread_mutex_unlock(&mutex);
> ```
>
> 生产者先获取 `mutex`，在 `while (count == MAX)` 循环中等待空槽；写入数据使 `count` 加 1 后，通过 `Pthread_cond_signal(&fill)` 通知消费者，最后解锁。消费路径对称：先获取 `mutex`，在 `while (count == 0)` 循环中等待数据；读取并累加 `sum` 使 `count` 减 1 后，通过 `Pthread_cond_signal(&empty)` 通知生产者，最后解锁。

> **等待线程结束并输出汇总**
>
> ```c
> Pthread_join(p, NULL);
> Pthread_join(c, NULL);
> printf("main: done (sum = %d, count = %d)\n", sum, count);
> ```
>
> 主线程等待生产者与消费者均结束后，读取最终的 `sum` 与 `count`。由于双方循环次数均为 `LOOPS = 6`，所有数据消费完毕后 `count` 应回到 `0`。

**记录 B（条件变量版有界缓冲区）**　运行前根据 `MAX = 2` 与 `LOOPS = 6`（生产 `0` 至 `5`），写出 `count` 允许的取值范围、预期最终 `sum` 的算式与数值，以及结束时的预期 `count`。

| `count` 允许取值范围 | 预期 `sum` 计算式 | 预期最终 `sum` | 预期最终 `count` |
| :--- | :--- | :--- | :--- |
| `0 <= count <= 2` | `0 + 1 + 2 + 3 + 4 + 5` | `15` | `0` |

编译并运行程序**两次**。记录每次运行观察到的消费数值序列（按实际打印顺序写出 6 个消费值）、日志中 `count` 出现过的最大值，以及末行的 `sum` 与 `count`。

```bash
gcc -Wall -pthread pc_cv.c -o pc_cv
```

```bash
echo $?
```

```bash
./pc_cv
```

| 运行次数 | 消费数值序列（共 6 项） | 日志中 `count` 最大值 | 末行 `sum` | 末行 `count` |
| :--- | :--- | :--- | :--- | :--- |
| 第一次 | `0, 1, 2, 3, 4, 5` | `2` | `15` | `0` |
| 第二次 | `0, 1, 2, 3, 4, 5` | `1` | `15` | `0` |

### 步骤 4：推演条件等待的锁归属与 `if` 失效过程

本步针对单槽模型（`MAX = 1`，初始 `count = 0`）进行手算推演。

**记录 C（锁归属与条件重查推演）**　第一部分假设消费者 `Tc1` 先于生产者 `Tp` 运行，按指定顺序填写每一步结束后 `mutex` 的归属（填写“Tc1”“Tp”或“无”）、`count` 的值，以及 `Tc1` 当前所处状态（填写“运行”“阻塞于 fill”或“就绪，待重获锁”）。

| 步骤 | 线程操作 | `mutex` 归属 | `count` 值 | `Tc1` 状态 |
| :--- | :--- | :--- | :--- | :--- |
| 初始 | 尚未进入临界区 | 无 | 0 | 就绪 |
| 1 | `Tc1` 调用 `Pthread_mutex_lock(&mutex)`，检查 `count == 0` 为真 | Tc1 | 0 | 运行（已持锁，条件成立，准备进入 wait） |
| 2 | `Tc1` 调用 `Pthread_cond_wait(&fill, &mutex)` | 无 | 0 | 阻塞于 fill |
| 3 | `Tp` 获取 `mutex`，调用 `put(0)` 写入数据 | Tp | 1 | 阻塞于 fill |
| 4 | `Tp` 调用 `Pthread_cond_signal(&fill)`（此时 `Tp` 尚未解锁） | Tp | 1 | 就绪，待重获锁 |
| 5 | `Tp` 调用 `Pthread_mutex_unlock(&mutex)`，`Tc1` 从 `wait` 返回 | Tc1 | 1 | 运行（wait 返回时已重新持有 `mutex`） |
| 6 | `Tc1` 再次检查 `while (count == 0)` 为假，调用 `get()` 并解锁 | 无 | 0 | 运行（取走数据后继续执行，已解锁） |

第二部分为对照情形（OSTEP Fig 30.9）：设存在 **1 个生产者 `Tp` 与 2 个消费者 `Tc1`、`Tc2`**，且程序将 `while (count == 0)` 误写为 `if (count == 0)`。假设在第 5 步 `Tp` 解锁之后、`Tc1` 重新获得 `mutex` 之前，`Tc2` 先获得 `mutex` 并执行 `get()` 取走数据随后解锁。填写随后 `Tc1` 重新获得 `mutex` 并从 `wait` 返回时的状态：

| `Tc1` 返回时 `count` 的实际值 | 使用 `if` 时 `Tc1` 下一步执行的操作及后果 | 改用 `while` 后 `Tc1` 下一步的动作 |
| :--- | :--- | :--- |
| `0`（唯一的 1 件数据已被 `Tc2` 取走） | 不再复查条件，直接执行 `get()`：从空缓冲区读出 `buffer[use_ptr]` 中的陈旧值（已被取走的 `0` 或未初始化数据），`count` 由 `0` 减为 `-1`，破坏 `0 <= count <= MAX` 的不变量；`sum` 被多加一个错误值，末行 `count` 也不再是 `0` | 重新执行 `while (count == 0)`，条件仍为真，于是再次调用 `Pthread_cond_wait(&fill, &mutex)` 重新阻塞并交出 `mutex`，等待生产者下一次 `signal`，不会读取空缓冲区 |

### 步骤 5：运行信号量版生产者-消费者程序并对照差异

**程序功能。** 缓冲区容量（`MAX = 2`）、循环次数（`LOOPS = 6`）以及输出格式与 `pc_cv.c` 完全相同，同步机制替换为三个信号量：`empty` 记录空槽许可数，`full` 记录数据许可数，`mutex` 保护对共享缓冲区和下标的互斥访问。

**`pc_sem.c` 完整代码**

```c
// OSTEP, chapter 31, figure 31.12 (pc_sem.c).
#include <stdio.h>
#include "common_threads.h"

#define MAX 2
#define LOOPS 6

int buffer[MAX];
int fill_ptr = 0;
int use_ptr = 0;
int count = 0;
int sum = 0;

sem_t empty;
sem_t full;
sem_t mutex;

void put(int value) {
    buffer[fill_ptr] = value;
    fill_ptr = (fill_ptr + 1) % MAX;
    count++;
    printf("produce: %d (count = %d)\n", value, count);
}

int get(void) {
    int tmp = buffer[use_ptr];
    use_ptr = (use_ptr + 1) % MAX;
    count--;
    printf("consume: %d (count = %d)\n", tmp, count);
    return tmp;
}

void *producer(void *arg) {
    for (int i = 0; i < LOOPS; i++) {
        Sem_wait(&empty);
        Sem_wait(&mutex);
        put(i);
        Sem_post(&mutex);
        Sem_post(&full);
    }
    return NULL;
}

void *consumer(void *arg) {
    for (int i = 0; i < LOOPS; i++) {
        Sem_wait(&full);
        Sem_wait(&mutex);
        int tmp = get();
        sum += tmp;
        Sem_post(&mutex);
        Sem_post(&empty);
    }
    return NULL;
}

int main(void) {
    pthread_t p, c;
    Sem_init(&empty, MAX);
    Sem_init(&full, 0);
    Sem_init(&mutex, 1);
    Pthread_create(&p, NULL, producer, NULL);
    Pthread_create(&c, NULL, consumer, NULL);
    Pthread_join(p, NULL);
    Pthread_join(c, NULL);
    printf("main: done (sum = %d, count = %d)\n", sum, count);
    return 0;
}
```

**代码讲解**

> **初始化三个信号量**
>
> ```c
> Sem_init(&empty, MAX);
> Sem_init(&full, 0);
> Sem_init(&mutex, 1);
> ```
>
> 初始时缓冲区为空，有 `MAX`（即 2）个空槽位、0 件已放入的数据，因此 `empty` 初值为 `MAX`，`full` 初值为 `0`。`mutex` 作为二值信号量提供互斥保护，初值为 `1`。

> **先领取资源许可，再进入互斥临界区**
>
> ```c
> Sem_wait(&empty);
> Sem_wait(&mutex);
> put(i);
> Sem_post(&mutex);
> Sem_post(&full);
> ```
>
> 生产者先调用 `Sem_wait(&empty)` 申请一个空槽许可；若此时已满，线程在未持有 `mutex` 的情况下阻塞等待。取得空槽许可后，再调用 `Sem_wait(&mutex)` 互斥地执行 `put(i)`，完成后立即 `Sem_post(&mutex)` 释放互斥锁，最后通过 `Sem_post(&full)` 增加一件数据许可并通知消费者。消费路径与之对称。

逐行阅读后，用以下命令比较条件变量版与信号量版的代码差异，观察互斥锁在两个版本中的位置变化。

```bash
diff -u pc_cv.c pc_sem.c
```

**记录 D（信号量版有界缓冲区）**　先填写三个信号量的初值及其含义，再编译并运行 `pc_sem` **两次**，记录实测结果。

| 信号量 | 初值 | 表达的含义 |
| :--- | :--- | :--- |
| `empty` | `MAX`（即 `2`） | 空槽许可数，等于缓冲区容量；生产者每 `Sem_wait(&empty)` 领取一个可写位置，初始有 2 个空位 |
| `full` | `0` | 已放入数据的许可数；初始缓冲区为空，消费者必须先在 `full` 上等待，每消费一件 `Sem_post(&empty)` 归还一个空槽 |
| `mutex` | `1` | 二值信号量，用作互斥锁，保护 `buffer`、`fill_ptr`、`use_ptr`、`count` 与 `sum` |

```bash
gcc -Wall -pthread pc_sem.c -o pc_sem
```

```bash
echo $?
```

```bash
./pc_sem
```

| 运行次数 | 消费数值序列（共 6 项） | 日志中 `count` 最大值 | 末行 `sum` | 末行 `count` |
| :--- | :--- | :--- | :--- | :--- |
| 第一次 | `0, 1, 2, 3, 4, 5` | `1` | `15` | `0` |
| 第二次 | `0, 1, 2, 3, 4, 5` | `2` | `15` | `0` |

### 步骤 6：实验结果分析

1. 结合记录 A，说明 `join_cv.c` 如何保证 `child` 一定在 `parent: end` 之前输出。若删除状态变量 `done`（OSTEP Fig 30.4），或删除互斥锁 `m`（OSTEP Fig 30.5），分别在什么调度顺序下会导致父线程永久阻塞？
2. 结合记录 B 和记录 C，说明消费者调用 `Pthread_cond_wait(&fill, &mutex)` 时对锁和线程状态的处理，以及第 4 步生产者调用 `signal` 后锁是否立刻转交给消费者。根据记录 C 第二部分，说明 `pc_cv.c` 为何必须使用 `while` 而不能使用 `if`。
3. 结合 `diff -u pc_cv.c pc_sem.c` 的结果与记录 B、D，比较两个版本中互斥锁（`mutex`）所处的位置差异。说明在 `pc_sem.c` 中为何必须先执行 `Sem_wait(&full)` 再执行 `Sem_wait(&mutex)`；若将两者顺序调换，当缓冲区为空且消费者先运行时会发生什么？

| 题号 | 分析与依据 |
| :--- | :--- |
| 1　顺序保证与三要素 | `join_cv.c` 依靠“状态变量 `done` + 互斥锁 `m` + 条件变量 `c`”三要素：子线程先打印 `child`，再持锁把 `done` 置 `1` 并 `Pthread_cond_signal(&c)`；父线程在 `thr_join` 中持锁用 `while (done == 0)` 复查，只有 `done` 仍为 `0` 才等待，因此无论子线程先跑到哪一步，`parent: end` 都必然在 `child` 之后输出（记录 A 两次运行均为 `parent: begin` / `child` / `parent: end`，退出状态 `0`）。删除 `done`（Fig 30.4）：父线程失去“子线程已完成”的判据，若子线程先运行并 `signal`（此刻没有等待者，通知丢失），父线程随后调用 `wait` 便永久阻塞。删除 `m`（Fig 30.5）：父线程在“检查 `done == 0` 为真”之后、真正挂入等待队列之前被抢占，子线程随即置 `done = 1` 并 `signal`，该通知因父线程尚未入队而丢失，父线程进入 `wait` 后永久阻塞；同时 `done` 的读写也失去原子性与可见性保证 |
| 2　wait 语义与 while | `Pthread_cond_wait(&fill, &mutex)` 要求调用时已持有 `mutex`，它原子地“把线程挂入 `fill` 队列 + 释放 `mutex` + 阻塞”，被唤醒后先重新竞争 `mutex`，拿到锁才从 `wait` 返回（记录 C：第 2 步锁归属变为“无”，第 5 步回到 `Tc1`）。第 4 步 `Tp` 的 `signal` 只把 `Tc1` 从等待队列移入就绪队列（“就绪，待重获锁”），锁仍在 `Tp` 手中，直到第 5 步 `unlock` 才真正转交，所以 `signal` 不会立刻把锁交给消费者。记录 C 第二部分说明为何必须用 `while`：`signal` 只表示“曾经有数据”，不保证 `Tc1` 醒来时条件仍成立——`Tc2` 抢先取走唯一数据后 `count` 已回到 `0`，若写成 `if`，`Tc1` 不再复查就直接 `get()`，读到空缓冲区中的陈旧值、`count` 减到 `-1`，不变量与 `sum` 均被破坏；写成 `while` 则条件复查为真而重新阻塞，把锁交还并等待下一次通知。这既是 Mesa 语义下“唤醒不等于条件成立”，也顺带覆盖了虚假唤醒 |
| 3　条件变量与信号量对照 | `diff -u` 显示两版的缓冲区、`put`/`get`、`MAX`/`LOOPS` 完全一致，差异只在同步原语：`pc_cv.c` 的 `mutex` 覆盖“检查条件 → 可能 `wait` → 存取 → `signal` → 解锁”整段，条件变量必须与同一把锁绑定，`wait` 在等待期间原子放锁、由通知者持锁进入临界区，因此必须用 `while` 复查；`pc_sem.c` 的 `mutex` 只包住 `put(i)` 与 `get()` 两行，`Sem_wait(&empty)`、`Sem_wait(&full)` 在锁外完成，阻塞时并不持有 `mutex`，“有无资源”由信号量计数自身记录，无需复查也不会丢失唤醒。必须先 `Sem_wait(&full)` 再 `Sem_wait(&mutex)`：先在锁外申请数据许可，无数据就在锁外睡眠，生产者随时能取得 `mutex` 执行 `put` 并 `Sem_post(&full)`。若调换顺序，消费者先持 `mutex` 再在空缓冲区上阻塞于 `full`，而生产者 `put` 前又必须先拿同一把 `mutex`，双方互等形成死锁。记录 B、D 的实测与预期一致：两次运行的消费序列均为 `0` 至 `5`，`count` 始终落在 `0` 至 `2`，末行 `sum = 15`、`count = 0` |

### 步骤 7：保存截图

- `imgs/lab8_cv.png`：保留两次 `./join_cv`（含 `echo $?`）和两次 `./pc_cv` 的命令与完整输出，分别对应记录 A、B。
- `imgs/lab8_sem.png`：保留 `diff -u pc_cv.c pc_sem.c` 与两次 `./pc_sem` 的命令与完整输出，对应记录 D。输出超出一屏时，可分段截取并拼接，须保留各条命令及其对应输出。

将本人实验环境的终端截图保存为 PNG，置于报告同级的 `imgs` 目录，并在 Markdown 预览中检查图像是否完整、清晰。

![条件变量程序运行结果](imgs/lab8_cv.png)

![信号量程序对比与运行结果](imgs/lab8_sem.png)

## 三、故障排查

- **GCC 提示找不到 `common_threads.h`。** 在 Ubuntu 执行步骤 1 的 `ls -l`，确认头文件与三个 C 文件位于同一目录。
- **在 macOS 上直接编译 `pc_sem.c` 报错。** `common_threads.h` 中的无名信号量宏仅在 Linux 下启用，请务必在 Ubuntu 虚拟机中编译并运行。
- **终端提示找不到可执行文件。** 检查 `gcc` 编译后的 `echo $?` 是否为 0，确认输出文件名拼写正确且运行命令以 `./` 开头。
- **`pc_cv` 或 `pc_sem` 两次运行中生产与消费的交替顺序不同。** 这属于正常现象。`MAX = 2` 允许连续生产两次或交替生产消费，只要每次消费序列均包含 `0` 至 `5` 且 `sum = 15`、`count = 0`、`0 <= count <= 2`，即满足不变量要求。
- **程序长期卡住不退出。** 检查是否改动了 `LOOPS` 导致生产与消费次数不匹配，或调换了 `Sem_wait(&full)` 与 `Sem_wait(&mutex)` 的顺序。恢复仓库原代码后重新编译。

## 四、选读：单条件变量的误唤醒与覆盖条件

在 `pc_cv.c` 中，生产者和消费者分别使用 `empty` 与 `fill` 两个条件变量。若改为仅使用一个条件变量 `cond`（OSTEP Fig 30.10），并同时运行 1 个生产者与 2 个消费者：当一名消费者取走数据并调用 `signal(&cond)` 时，系统可能唤醒另一名等待数据的消费者而非生产者；被唤醒的消费者在 `while (count == 0)` 检查后再次阻塞，最终所有线程均处于阻塞状态。因此，等待不同条件的线程应拆分到各自独立的条件变量队列。

当多个线程等待同一资源但各自需求不同（例如内存分配器中，线程 A 需要 100 字节、线程 B 需要 10 字节，释放 50 字节后无法确定应唤醒哪一个线程）时，可将 `pthread_cond_signal` 替换为 `pthread_cond_broadcast` 唤醒全部等待者，再由各线程的 `while` 循环自行复查条件（OSTEP §30.3 覆盖条件）。本节供课堂讨论，不要求编写代码或提交截图。

## 五、提交要求

提交目录包含以下三个文件：

```text
学号姓名/
└── Lab8/
    ├── Lab8.md
    └── imgs/
        ├── lab8_cv.png
        └── lab8_sem.png
```

提交前核对：

- 记录 A 至 D 的预测、手算、实测与说明均已填写，三道分析题均已作答。
- 记录 A、B、D 的实测数据与本人运行截图一致；记录 C 按给定顺序手算。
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

本次提交范围应限定为本人 Lab8 的上述三个文件。其他作业或越界修改按 README 处理，已经提交的历史作业应保留。PR 标题为：

```text
[学号姓名]Lab8作业提交
```

右方括号与 Lab8 之间不含空格，其余流程按仓库根目录 README 执行。

## 六、截止时间

**北京时间 2026 年 12 月 7 日 24:00（即 12 月 8 日 00:00）。**

提交时间以 GitHub 记录的最后一次向 PR 推送的时间为准。本次作业满分 10 分，迟交分档及 48 小时修正期的适用条件见仓库根目录 README 第 4 节。
