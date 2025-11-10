#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/sched.h>
#include <aarch64/mmu.h>
#include <common/list.h>
#include <common/string.h>
#include <kernel/printk.h>
#include <common/spinlock.h>

Proc root_proc;
static SpinLock ptree_lock;     // 进程树锁
static int next_pid = 1;        // 下一个可用的PID

void kernel_entry();
void proc_entry();
void proc_entry_trampoline();

// init_kproc initializes the kernel process
// NOTE: should call after kinit
void init_kproc()
{
    init_spinlock(&ptree_lock);
    
    // 初始化root_proc并启动
    init_proc(&root_proc);
    root_proc.parent = &root_proc;
    start_proc(&root_proc, kernel_entry, 123456);
}

void init_proc(Proc *p)
{
    // 初始化进程：分配kstack和pid
    memset(p, 0, sizeof(Proc));
    
    // 分配内核栈
    p->kstack = kalloc_page();
    ASSERT(p->kstack != NULL);
    
    // 分配pid
    acquire_spinlock(&ptree_lock);
    p->pid = next_pid++;
    release_spinlock(&ptree_lock);
    
    // 初始化其他字段
    p->state = UNUSED;
    p->killed = false;
    p->idle = false;
    p->exitcode = 0;
    p->parent = NULL;
    
    // 初始化信号量和链表
    init_sem(&p->childexit, 0);
    init_list_node(&p->children);
    init_list_node(&p->ptnode);
    init_schinfo(&p->schinfo);
    
    // 初始化内核上下文（在栈顶）
    p->kcontext = (KernelContext *)((u64)p->kstack + PAGE_SIZE - sizeof(KernelContext));
    memset(p->kcontext, 0, sizeof(KernelContext));
    p->ucontext = NULL;
}

Proc *create_proc()
{
    Proc *p = kalloc(sizeof(Proc));
    init_proc(p);
    return p;
}

void set_parent_to_this(Proc *proc)
{
    // 设置进程的父进程为thisproc
    acquire_spinlock(&ptree_lock);
    ASSERT(proc->parent == NULL);
    proc->parent = thisproc();
    _insert_into_list(&proc->parent->children, &proc->ptnode);
    release_spinlock(&ptree_lock);
}

int start_proc(Proc *p, void (*entry)(u64), u64 arg)
{
    // 1. 如果parent为NULL，设置为root_proc
    acquire_spinlock(&ptree_lock);
    if (p->parent == NULL) {
        p->parent = &root_proc;
        _insert_into_list(&root_proc.children, &p->ptnode);
    }
    release_spinlock(&ptree_lock);
    
    // 2. 设置kcontext，使进程从proc_entry_trampoline开始执行
    // proc_entry_trampoline会从x19, x20中读取参数并调用proc_entry(entry, arg)
    p->kcontext->x30 = (u64)proc_entry_trampoline;
    p->kcontext->x19 = (u64)entry;  // entry函数指针
    p->kcontext->x20 = arg;         // 参数
    p->kcontext->sp = (u64)p->kcontext; // 栈指针：指向kcontext
    
    // 3. 激活进程并返回pid
    activate_proc(p);
    return p->pid;
}

int wait(int *exitcode)
{
    // 等待子进程退出
    while (1) {
        acquire_spinlock(&ptree_lock);
        
        // 1. 检查是否有子进程
        if (_empty_list(&thisproc()->children)) {
            release_spinlock(&ptree_lock);
            return -1; // 没有子进程
        }
        
        // 查找ZOMBIE状态的子进程
        Proc *zombie_child = NULL;
        ListNode *node = thisproc()->children.next;
        for (; node != &thisproc()->children; node = node->next) {
            Proc *child = container_of(node, Proc, ptnode);
            if (is_zombie(child)) {
                zombie_child = child;
                break;
            }
        }
        
        if (zombie_child) {
            // 找到了zombie子进程，清理它
            int pid = zombie_child->pid;
            if (exitcode)
                *exitcode = zombie_child->exitcode;
            
            // 从父进程的子进程列表中移除
            _detach_from_list(&zombie_child->ptnode);
            release_spinlock(&ptree_lock);
            
            // 释放进程资源
            kfree_page(zombie_child->kstack);
            kfree(zombie_child);
            
            return pid;
        }
        
        release_spinlock(&ptree_lock);
        
        // 2. 等待childexit信号量
        wait_sem(&thisproc()->childexit);
    }
}

NO_RETURN void exit(int code)
{
    auto this = thisproc();
    
    // 1. 设置退出码
    this->exitcode = code;
    
    acquire_spinlock(&ptree_lock);
    
    // 2. 将所有子进程转移给root_proc
    while (!_empty_list(&this->children)) {
        ListNode *node = this->children.next;
        Proc *child = container_of(node, Proc, ptnode);
        
        _detach_from_list(&child->ptnode);
        
        child->parent = &root_proc;
        _insert_into_list(&root_proc.children, &child->ptnode);
        
        // 如果子进程是zombie，通知root_proc
        if (is_zombie(child)) {
            post_sem(&root_proc.childexit);
        }
    }
    
    // 3. 通知父进程
    post_sem(&this->parent->childexit);
    
    release_spinlock(&ptree_lock);
    
    // 4. 调度到ZOMBIE状态
    acquire_sched_lock();
    sched(ZOMBIE);
    
    PANIC(); // should not reach here!
}