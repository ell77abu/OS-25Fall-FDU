#pragma once

#include <common/defines.h>
#include <common/list.h>
#include <common/sem.h>
#include <common/rbtree.h>

enum procstate { UNUSED, RUNNABLE, RUNNING, SLEEPING, ZOMBIE };

typedef struct UserContext {
    // TODO: customize your trap frame
    u64 spsr, elr;
    u64 x[18];  // x?-x?
} UserContext;

typedef struct KernelContext {
    // TODO: customize your context
    u64 lr, x0, x1; // 存上下文时向栈上存lr,x0,x1
    u64 x[11];  // x19-x29，要给他们预留好空间，否则栈溢出代码会乱
    // 后续代码通过该struct访问当时栈上存的东西
} KernelContext;

// embeded data for procs
struct schinfo {    // 与调度队列设计强相关
    // TODO: customize your sched info
    ListNOde rq;    // 所有处于running/runable状态的进程串到链表rq中。（全局）创建进程的时候从rq里挑
    // 还可以有nice值、或者不用链表而是红黑树...等等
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
    struct schinfo schinfo;     // 类似sche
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
