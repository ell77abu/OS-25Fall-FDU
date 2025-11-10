#include <kernel/sched.h>
#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/printk.h>
#include <aarch64/intrinsic.h>
#include <aarch64/mmu.h>
#include <kernel/cpu.h>
#include <common/rbtree.h>
#include <common/string.h>

extern bool panic_flag;

extern void swtch(KernelContext *new_ctx, KernelContext **old_ctx);


// 初始化全局调度器和每个 CPU 的调度信息
void init_sched()
{
    // 为每个 CPU 初始化调度器结构 (Scheduler)
    for (int i = 0; i < NCPU; i++) {
        // 初始化 CPU 局部调度锁和运行队列
        init_spinlock(&cpus[i].sched.lock);
        init_list_node(&cpus[i].sched.queue);
        cpus[i].sched.thisproc = NULL;
        
        // 创建并设置每个 CPU 的 idle 进程
        // 使用页分配器避免复杂的 kalloc 依赖
        Proc *idle = kalloc_page();
        memset(idle, 0, sizeof(Proc));
        idle->idle = true;
        idle->state = RUNNING;
        idle->pid = -1;  // idle 进程 PID 标记
        
        // 初始化 idle 进程的内核栈和上下文
        idle->kstack = kalloc_page();
        // kcontext 位于内核栈页顶端（栈向下增长）
        idle->kcontext = (KernelContext *)((u64)idle->kstack + PAGE_SIZE - sizeof(KernelContext));
        memset(idle->kcontext, 0, sizeof(KernelContext));
        idle->kcontext->sp = (u64)idle->kcontext; // 栈指针指向 kcontext
        
        // 绑定 idle 进程到 CPU 调度器
        cpus[i].sched.idle = idle;
        cpus[i].sched.thisproc = idle;
    }
}

// 获取当前 CPU 正在运行的进程
// 返回当前 Proc 指针
Proc *thisproc()
{
    return cpus[cpuid()].sched.thisproc;
}

// 初始化进程的调度节点信息。
void init_schinfo(struct schinfo *p)
{
    init_list_node(&p->node);
}

// 获取当前 CPU 的调度锁。

void acquire_sched_lock()
{
    acquire_spinlock(&cpus[cpuid()].sched.lock);
}

// 释放当前CPU调度锁
void release_sched_lock()
{
    release_spinlock(&cpus[cpuid()].sched.lock);
}

// 检查进程是否处于zombie (加锁访问)
bool is_zombie(Proc *p)     // 传入p：待检查的进程
{
    bool r;
    acquire_sched_lock();
    r = p->state == ZOMBIE;
    release_sched_lock();
    return r;   // 如果是 ZOMBIE, 返回 true
}

// 激活进程p：将进程状态设为RUNNABLE，并加入队列
bool activate_proc(Proc *p)
{
    // 简单的负载均衡：总是选择CPU0队列
    int cpu_id = 0;
    acquire_spinlock(&cpus[cpu_id].sched.lock);
    
    // 进程已在运行或可运行，无需激活
    if (p->state == RUNNING || p->state == RUNNABLE) {
        release_spinlock(&cpus[cpu_id].sched.lock);
        return false;
    } 
    
    // 从SLEEPING/UNUSED -> RUNNABLE, 并入队
    if (p->state == SLEEPING || p->state == UNUSED) {
        p->state = RUNNABLE;
        _insert_into_list(&cpus[cpu_id].sched.queue, &p->schinfo.node);
        release_spinlock(&cpus[cpu_id].sched.lock);
        return true;    // 成功激活
    } 
    
    PANIC(); // 进程状态异常
    return false;
}

// 更新当前进程状态，并在 RUNNABLE 时入队
static void update_this_state(enum procstate new_state)
{
    auto this = thisproc();
    this->state = new_state;
    
    // 如果是 RUNNABLE 且不是 idle 进程，将其放回运行队列末尾
    if (new_state == RUNNABLE && !this->idle) {
        _insert_into_list(&cpus[cpuid()].sched.queue, &this->schinfo.node);
    }
}

// 从运行队列中选择下一个进程。
static Proc *pick_next()    // 选中的下一个 Proc 指针，若无则返回 idle 进程
{
    auto sched = &cpus[cpuid()].sched;
    
    // 队列不为空，取出队列头部的进程 (FIFO)
    if (!_empty_list(&sched->queue)) {
        ListNode *node = sched->queue.next;
        _detach_from_list(node);
        return container_of(node, Proc, schinfo.node);
    }
    
    // 队列为空，运行 idle 进程
    return sched->idle;
}

// 更新当前CPU的thisproc指针
static void update_this_proc(Proc *p)   // 新的当前进程
{
    cpus[cpuid()].sched.thisproc = p;
}

// 核心调度器
// 在持有调度锁的情况下调用


void sched(enum procstate new_state)    // new_state: 当前进程即将进入的新状态
{
    auto old_proc = thisproc();
    ASSERT(old_proc->state == RUNNING); // 确保调用者是 RUNNING 状态
    
    // 1. 更新当前进程状态，并在需要时入队
    update_this_state(new_state);
    
    // 2. 选择下一个进程
    auto next_proc = pick_next();
    
    // 3. 更新 thisproc 指针
    update_this_proc(next_proc);
    
    // 4. 更新新进程状态
    ASSERT(next_proc->state == RUNNABLE || next_proc->idle);
    next_proc->state = RUNNING;
    
    // 5. 如果进程发生变化，执行上下文切换
    if (next_proc != old_proc) {
        swtch(next_proc->kcontext, &old_proc->kcontext);
    }
    
    // 6. 切换完成后，释放调度锁 (swtch 返回到这里)
    release_sched_lock();
}


// 新进程的入口点，用于从内核上下文切换到用户代码

u64 proc_entry(void (*entry)(u64), u64 arg) //entry:用户代码入口函数指针 arg: 传递给用户代码的参数
{
    // 释放调度锁，设置返回地址，并返回参数
    release_sched_lock();
    set_return_addr(entry);
    return arg;
}