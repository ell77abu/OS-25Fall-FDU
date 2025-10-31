#pragma once

#include <kernel/proc.h>
#include <common/rbtree.h>

#define NCPU 4

struct sched {
    // 当前 CPU 运行的进程
    Proc *thisproc;
    // idle 进程
    Proc *idle;
    // 就绪队列
    ListNode queue;
};

struct cpu {
    bool online;
    struct rb_root_ timer;
    struct sched sched;
};

extern struct cpu cpus[NCPU];

void set_cpu_on();
void set_cpu_off();
