#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/sched.h>
#include <aarch64/mmu.h>
#include <common/list.h>
#include <common/string.h>
#include <kernel/printk.h>

Proc root_proc;

void kernel_entry();
void proc_entry();
void proc_entry_wrapper();

// init_kproc initializes the kernel process
// NOTE: should call after kinit
static SpinLock pid_lock;       // pid分配锁
static int pid_allocator = 0;   // pid分配器
static SpinLock ptree_lock;     // 进程树锁

void init_kproc()
{
    // 1. 初始化两个自旋锁
    init_spinlock(&pid_lock);
    init_spinlock(&ptree_lock);

    // 2. 初始化 root_proc
    init_proc(&root_proc);
    root_proc.parent = &root_proc;                      // 根进程的父进程指向自己
    start_proc(&root_proc, kernel_entry, 123456);       // 启动根进程 
}

void init_proc(Proc *p)
{
    // 清零进程结构
    memset(p, 0, sizeof(Proc));
    
    // 分配 pid
    acquire_spinlock(&pid_lock);
    p->pid = pid_allocator++;
    release_spinlock(&pid_lock);
    
    // 分配内核栈 (假设栈大小为一个页面)
    p->kstack = kalloc_page();
    
    // 初始化调度信息
    init_schinfo(&p->schinfo);
    
    // 初始化子进程退出信号量
    init_sem(&p->childexit, 0);
    
    // 初始化子进程列表
    init_list_node(&p->children);
    init_list_node(&p->ptnode);
    
    // 初始化状态
    p->state = UNUSED;
    p->idle = false;
    p->killed = false;
    p->parent = NULL;
    
    // 分配内核上下文 (在栈顶)
    p->kcontext = (KernelContext *)((u64)p->kstack + 4096 - sizeof(KernelContext));
    memset(p->kcontext, 0, sizeof(KernelContext));
}

Proc *create_proc()
{
    Proc *p = kalloc(sizeof(Proc));
    init_proc(p);
    return p;
}

void set_parent_to_this(Proc *proc)
{
    auto this = thisproc();
    
    // 锁定进程树
    acquire_spinlock(&ptree_lock);
    
    // 设置父进程
    proc->parent = this;
    
    // 将进程加入父进程的子进程列表
    _insert_into_list(&this->children, &proc->ptnode);
    
    // 解锁进程树
    release_spinlock(&ptree_lock);
}

int start_proc(Proc *p, void (*entry)(u64), u64 arg)
{
    // 1. 如果父进程为空，设置为 root_proc
    if (p->parent == NULL) {
        acquire_spinlock(&ptree_lock);
        p->parent = &root_proc;
        _insert_into_list(&root_proc.children, &p->ptnode);
        release_spinlock(&ptree_lock);
    }
    
    // 2. 设置内核上下文，使进程从 proc_entry 开始执行
    // proc_entry(entry, arg) 期望 x0=entry, x1=arg
    // swtch 会恢复 x19-x30，所以我们将参数保存在 callee-saved 寄存器中
    // 然后让返回地址指向一个包装函数，该函数将参数移到 x0, x1
    
    // 重新计算 kcontext 位置：栈顶向下预留空间
    u64 stack_top = (u64)p->kstack + 4096;
    p->kcontext = (KernelContext *)(stack_top - sizeof(KernelContext));
    
    // 设置 callee-saved 寄存器来传递参数
    p->kcontext->x19 = (u64)entry;  // 第一个参数
    p->kcontext->x20 = arg;          // 第二个参数
    p->kcontext->x21 = 0;
    p->kcontext->x22 = 0;
    p->kcontext->x23 = 0;
    p->kcontext->x24 = 0;
    p->kcontext->x25 = 0;
    p->kcontext->x26 = 0;
    p->kcontext->x27 = 0;
    p->kcontext->x28 = 0;
    p->kcontext->x29 = 0;  // fp
    
    // 设置返回地址为 proc_entry_wrapper
    p->kcontext->x30 = (u64)proc_entry_wrapper;
    
    // 设置栈指针为 kcontext 的地址
    p->kcontext->sp = (u64)p->kcontext;
    
    // 3. 激活进程
    activate_proc(p);
    
    return p->pid;
}

int wait(int *exitcode)
{
    auto this = thisproc();
    
    // 1. 检查是否有子进程
    acquire_spinlock(&ptree_lock);
    bool has_children = !_empty_list(&this->children);
    release_spinlock(&ptree_lock);
    
    if (!has_children) {
        return -1;
    }
    
    // 2. 等待子进程退出信号
    wait_sem(&this->childexit);
    
    // 3. 查找并清理已退出的子进程
    acquire_spinlock(&ptree_lock);
    
    Proc *child = NULL;
    _for_in_list(node, &this->children) {
        Proc *p = container_of(node, Proc, ptnode);
        if (p->state == ZOMBIE) {
            child = p;
            break;
        }
    }
    
    if (child == NULL) {
        // 没有找到僵尸进程，这不应该发生
        release_spinlock(&ptree_lock);
        PANIC();
    }
    
    // 从父进程的子进程列表中移除
    _detach_from_list(&child->ptnode);
    
    release_spinlock(&ptree_lock);
    
    // 保存退出码和 pid
    int pid = child->pid;
    if (exitcode) {
        *exitcode = child->exitcode;
    }
    
    // 释放子进程资源
    kfree_page(child->kstack);
    kfree(child);
    
    return pid;
}

NO_RETURN void exit(int code)
{
    auto this = thisproc();
    
    // 1. 设置退出码
    this->exitcode = code;
    
    // 2. 清理资源（暂时保留内核栈，父进程 wait 时再释放）
    // 这里可以清理其他资源，如文件描述符等
    
    // 3. 将子进程转移给 root_proc
    acquire_spinlock(&ptree_lock);
    
    // 遍历所有子进程
    if (!_empty_list(&this->children)) {
        _for_in_list(node, &this->children) {
            Proc *child = container_of(node, Proc, ptnode);
            child->parent = &root_proc;
            
            // 如果子进程是僵尸进程，通知 root_proc
            if (child->state == ZOMBIE) {
                post_sem(&root_proc.childexit);
            }
        }
        
        // 将所有子进程移到 root_proc 的子进程列表
        _merge_list(&root_proc.children, &this->children);
        init_list_node(&this->children);
    }
    
    // 通知父进程
    post_sem(&this->parent->childexit);
    
    release_spinlock(&ptree_lock);
    
    // 4. 调度到 ZOMBIE 状态
    acquire_sched_lock();
    sched(ZOMBIE);
    
    PANIC(); // 不应该执行到这里
}
