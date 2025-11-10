#pragma once

#include <common/defines.h>
#include <common/list.h>
#include <common/sem.h>
#include <common/rbtree.h>

enum procstate { UNUSED, RUNNABLE, RUNNING, SLEEPING, ZOMBIE }; // 进程状态

typedef struct UserContext {
    u64 x[31];      // 31个通用寄存器
    u64 sp;         // 用户栈指针
    u64 elr;        // 异常返回地址
    u64 spsr;       // 保存的程序状态寄存器
} UserContext;    // 用户态上下文结构

// 保存内核态寄存器，用于进程切换
typedef struct KernelContext {
    // 仅包含进程切换时需要保存的callee-saved寄存器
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
    u64 x29;        // frame pointer (FP)
    u64 x30;        // link register (返回地址LR)
    u64 sp;         // 内核栈指针
} KernelContext;

// 调度信息嵌入结构
// 用于将 Proc 结构体链接到调度器的运行队列
struct schinfo {
    ListNode node;      // 调度队列节点(一个完整的双向链表节点)
};

typedef struct Proc {
    bool killed;
    bool idle;
    int pid;
    int exitcode;
    enum procstate state;

    // 进程同步与关系
    Semaphore childexit;    // 等待子进程退出信号量
    ListNode children;      // 子进程链表节点头
    ListNode ptnode;        // 进程树节点 (用于挂载到父进程的 children 列表)

    // 调度和上下文
    struct Proc *parent;
    struct schinfo schinfo;
    void *kstack;           // 内核栈基地址
    UserContext *ucontext;  // 用户态上下文指针 (中断/异常用)
    KernelContext *kcontext;    // 内核态上下文指针 (进程切换用)
} Proc;


// 进程管理函数声明
void init_kproc();
void init_proc(Proc *);
Proc *create_proc();
int start_proc(Proc *, void (*entry)(u64), u64 arg);
NO_RETURN void exit(int code);
int wait(int *exitcode);
