#pragma once

#include <kernel/proc.h>
#include <common/rbtree.h>

#define NCPU 4

// 调度器信息：每个CPU的调度队列和锁
struct sched {
    SpinLock lock;          // 调度锁
    ListNode queue;         // 可运行进程队列
    Proc *thisproc;         // 当前CPU正在运行的进程
    Proc *idle;             // 每个CPU的idle进程
};

// CPU信息：在线状态和定时器根节点
struct cpu {
    bool online;
    struct rb_root_ timer;
    struct sched sched;
};

extern struct cpu cpus[NCPU];

void set_cpu_on();
void set_cpu_off();
