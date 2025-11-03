#pragma once

#include <common/defines.h>
#include <common/list.h>
#include <common/sem.h>
#include <common/rbtree.h>

enum procstate { UNUSED, RUNNABLE, RUNNING, SLEEPING, ZOMBIE };

typedef struct UserContext {
    u64 spsr, elr;  // save program status register, exception link register
    u64 x[30];      // general purpose registers x0-x29
    u64 lr, __reserved;     // link register and reserved for 16-byte alignment
    u64 tpidr, sp;          // thread pointer and stack pointer
} UserContext;

typedef struct KernelContext {
    // TODO: customize your context
    u64 lr, x0, x1;     // 存上下文时向栈上存lr,x0,x1
    u64 x[11];          // x19-x29，要给他们预留好空间，否则栈溢出代码会乱
    // 后续代码通过该struct访问当时栈上存的东西
} KernelContext;

// embeded data for procs
struct schinfo {
    // Round-Robin 调度算法的就绪队列节点
    ListNode rq;
};

typedef struct Proc {
    bool killed;                // 初始值为 0
    bool idle;
    int pid;                    // 进程释放后，pid要回收
    int exitcode;               // 进程退出码
    enum procstate state;       // 5种
    Semaphore childexit;
    ListNode children;          // 子进程链表头节点
    ListNode ptnode;            // 在父进程子进程链表中的节点 (process tree node)
    struct Proc *parent;        // 指向父进程的指针
    struct schinfo schinfo;
    void *kstack;               // 进程内核栈起始地址 (idle进程不需要内核栈)
    UserContext *ucontext;
    KernelContext *kcontext;
} Proc;

void init_kproc();
void init_proc(Proc *);
Proc *create_proc();
int start_proc(Proc *, void (*entry)(u64), u64 arg);
NO_RETURN void exit(int code);
int wait(int *exitcode);
