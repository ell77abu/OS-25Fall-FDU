#pragma once

#include <kernel/proc.h>
#include <common/rbtree.h>

#define NCPU 4

struct sched {
    
    ListNode runnable_queue;     // 就绪队列
    Proc *this_proc;    // 当前 CPU 运行的进程
    Proc *idle_proc;    // idle 进程
};

struct cpu {
    bool online;
    struct rb_root_ timer;
    struct sched sched;
};

extern struct cpu cpus[NCPU];

void set_cpu_on();
void set_cpu_off();
