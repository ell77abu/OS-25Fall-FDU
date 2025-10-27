#pragma once

#include <kernel/proc.h>
#include <common/rbtree.h>

#define NCPU 4

struct sched {
    // TODO: customize your sched info
    struct proc* thisproc;
    struct proc* idle;
};

struct cpu {
    bool online;
    struct rb_root_ timer;
    struct sched sched;
};

extern struct cpu cpus[NCPU];   // 可通过cpus[cpu_id].sched来访问内嵌进去的东西。
// 自由修改cpu信息，降低了模块间耦合。
void set_cpu_on();
void set_cpu_off();
