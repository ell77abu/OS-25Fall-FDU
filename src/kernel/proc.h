#pragma once

#include <common/defines.h>
#include <common/list.h>
#include <common/sem.h>
#include <common/rbtree.h>
#include <kernel/pt.h>

enum procstate { UNUSED, RUNNABLE, RUNNING, SLEEPING, ZOMBIE };

typedef struct UserContext {
    // 保存用户态寄存器，用于trap时保存和恢复 UserContext
    u64 x[31];      // x0-x30 通用寄存器
    u64 sp;         // 栈指针
    u64 elr;        // 异常返回地址
    u64 spsr;       // 保存的程序状态寄存器
} UserContext;

typedef struct KernelContext {
    // 保存内核态寄存器，用于进程切换 KernelContext
    // 只需要保存callee-saved寄存器 x19-x29, x30
    u64 x19;
    u64 x20;
    u64 x21;
    u64 x22;
    u64 x23;
    u64 x24;
    u64 x25;
    u64 x26;
    u64 x27;
    u64 x28;
    u64 x29;        // frame pointer
    u64 x30;        // link register (return address)
    u64 sp;         // 栈指针
} KernelContext;

// embeded data for procs
struct schinfo {
    ListNode node;
};

typedef struct Proc {
    bool killed;
    bool idle;
    int pid;
    int exitcode;
    enum procstate state;
    Semaphore childexit;
    ListNode children;
    ListNode ptnode;
    struct Proc *parent;
    struct schinfo schinfo;
    struct pgdir pgdir;
    void *kstack;
    UserContext *ucontext;
    KernelContext *kcontext;
} Proc;

void init_kproc();
void init_proc(Proc *);
Proc *create_proc();
int start_proc(Proc *, void (*entry)(u64), u64 arg);
NO_RETURN void exit(int code);
int wait(int *exitcode);
int kill(int pid);