#pragma once

#include <common/defines.h>
#include <common/list.h>
#include <common/sem.h>
#include <common/rbtree.h>
#include <kernel/cpu.h>
#include <kernel/pt.h>

// 进程状态枚举
enum procstate { UNUSED, RUNNABLE, RUNNING, SLEEPING, ZOMBIE };

// 用户上下文：保存用户模式下的寄存器状态
typedef struct UserContext {
    // 保留用于用户模式陷阱，当前未使用
    u64 tpidr, sp;  // 线程ID寄存器和栈指针
    // 特殊寄存器
    u64 spsr, elr;  // 程序状态寄存器和异常链接寄存器
    // x30 (链接寄存器)，预留 8 字节用于对齐
    u64 lr, __reserved;
    // 通用寄存器，x0 ~ x29
    u64 x[30];
} UserContext;

// 内核上下文：保存被调用者保存的寄存器
typedef struct KernelContext {
    // 通用寄存器，x19 ~ x29（被调用者保存寄存器）
    u64 x[11];
    // 链接寄存器，用于跳转到进程代码
    u64 lr;
    // 参数 0 和 1（用于传递函数入口和参数）
    u64 x0;
    u64 x1;
} KernelContext;

// 进程的调度信息（嵌入数据）
struct schinfo {
    // 用于轮询调度的红黑树节点
    struct rb_node_ sched_node;
    // 进程上次运行的时间戳
    u64 timestamp;
};

// 进程结构体
typedef struct Proc {
    bool killed;              // 是否被杀死
    bool idle;                // 是否为空闲进程
    int pid;                  // 进程ID
    int exitcode;             // 退出码
    enum procstate state;     // 进程状态
    Semaphore childexit;      // 子进程退出信号量
    ListNode children;        // 子进程链表节点
    ListNode ptnode;          // 进程树节点
    struct Proc *parent;      // 父进程指针
    struct schinfo schinfo;   // 调度信息
    struct pgdir pgdir;       // 页表目录
    void *kstack;             // 内核栈指针
    UserContext *ucontext;    // 用户上下文指针
    KernelContext *kcontext;  // 内核上下文指针
} Proc;

// 初始化内核进程
void init_kproc();
// 初始化进程
void init_proc(Proc *);
// 创建新进程
Proc *create_proc();
// 启动进程
int start_proc(Proc *, void (*entry)(u64), u64 arg);
// 退出进程（不返回）
NO_RETURN void exit(int code);
// 等待子进程退出
int wait(int *exitcode);
// 杀死指定进程
int kill(int pid);

// 调试宏：打印当前CPU、文件名和行号
#define FILE_LINE_PROBE printk("CPU %d: %s:%d\n", cpuid(), __FILE__, __LINE__)
// 调试宏：打印当前CPU、文件名、行号和自定义消息
#define FILE_LINE_PROBE_MSG(x) printk("CPU %d: %s:%d, %s\n", cpuid(), __FILE__, __LINE__, x)