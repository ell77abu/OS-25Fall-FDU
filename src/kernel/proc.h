#pragma once

#include <common/defines.h>
#include <common/list.h>
#include <common/sem.h>
#include <common/rbtree.h>

enum procstate { UNUSED, RUNNABLE, RUNNING, SLEEPING, ZOMBIE };

typedef struct UserContext {
    // ~TODO: customize your trap frame
    // 保存通用寄存器 x0-x30
    // u64 x[31];
    // // 保存栈指针 sp_el0
    // u64 sp;
    // // 保存程序计数器 elr_el1
    // u64 elr;
    // // 保存程序状态寄存器 spsr_el1
    // u64 spsr;
    u64 spsr, elr;
    u64 x[18];  // x?-x?
} UserContext;

typedef struct KernelContext {
    // TODO: customize your context
    u64 lr, x0, x1; // 存上下文时向栈上存lr,x0,x1
    u64 x[11];  // x19-x29，要给他们预留好空间，否则栈溢出代码会乱
    // 后续代码通过该struct访问当时栈上存的东西

    
    // // ARM64 callee-saved 寄存器
    // // x19-x28 (10个寄存器)
    // u64 x19;
    // u64 x20;
    // u64 x21;
    // u64 x22;
    // u64 x23;
    // u64 x24;
    // u64 x25;
    // u64 x26;
    // u64 x27;
    // u64 x28;
    // // 帧指针和链接寄存器
    // u64 x29; // fp
    // u64 x30; // lr (返回地址)
    // // 栈指针
    // u64 sp;
} KernelContext;

// embeded data for procs
struct schinfo {
    // 进程在调度队列中的链表节点
    ListNode rq;
};

typedef struct Proc {
    bool killed;
    bool idle;
    int pid;
    int exitcode;
    enum procstate state;       // 5种
    Semaphore childexit;
    ListNode children;
    ListNode ptnode;
    struct Proc *parent;
    struct schinfo schinfo;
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
