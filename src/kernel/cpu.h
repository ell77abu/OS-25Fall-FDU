#pragma once

#include <kernel/proc.h>
#include <common/rbtree.h>

#define NCPU 4

struct sched {
    // 调度器信息：每个CPU的调度队列和锁
    SpinLock lock;          // 调度锁
    ListNode queue;         // 可运行进程队列
    Proc *thisproc;         // 当前CPU正在运行的进程
    Proc *idle;             // 每个CPU的idle进程
};

struct cpu {
    bool online;
    struct rb_root_ timer;
    struct sched sched;
};

extern struct cpu cpus[NCPU];

void set_cpu_on();
void set_cpu_off();
