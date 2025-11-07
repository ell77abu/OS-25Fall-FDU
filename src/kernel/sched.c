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

void init_sched()
{
    // 初始化调度器
    // 1. 初始化资源（锁、信号量）
    // 2. 初始化每个CPU的调度器信息
    for (int i = 0; i < NCPU; i++) {
        init_spinlock(&cpus[i].sched.lock);
        init_list_node(&cpus[i].sched.queue);
        cpus[i].sched.thisproc = NULL;
        
        // 为每个CPU创建idle进程
        // 直接分配页而不是使用kalloc，避免复杂的内存分配
        Proc *idle = kalloc_page();
        memset(idle, 0, sizeof(Proc));
        idle->idle = true;
        idle->state = RUNNING;
        idle->pid = -1;  // idle进程的pid为-1
        
        // 为idle进程分配kstack和kcontext
        idle->kstack = kalloc_page();
        idle->kcontext = (KernelContext *)((u64)idle->kstack + PAGE_SIZE - sizeof(KernelContext));
        memset(idle->kcontext, 0, sizeof(KernelContext));
        idle->kcontext->sp = (u64)idle->kcontext;
        
        cpus[i].sched.idle = idle;
        cpus[i].sched.thisproc = idle;
    }
}

Proc *thisproc()
{
    // 返回当前CPU正在运行的进程
    return cpus[cpuid()].sched.thisproc;
}

void init_schinfo(struct schinfo *p)
{
    // 初始化进程的调度信息
    init_list_node(&p->node);
}

void acquire_sched_lock()
{
    // 获取当前CPU的调度锁
    acquire_spinlock(&cpus[cpuid()].sched.lock);
}

void release_sched_lock()
{
    // 释放当前CPU的调度锁
    release_spinlock(&cpus[cpuid()].sched.lock);
}

bool is_zombie(Proc *p)
{
    bool r;
    acquire_sched_lock();
    r = p->state == ZOMBIE;
    release_sched_lock();
    return r;
}

bool activate_proc(Proc *p)
{
    // 激活进程：将SLEEPING/UNUSED状态的进程变为RUNNABLE并加入调度队列
    // 选择第一个CPU的调度队列（简单的负载均衡）
    int cpu_id = 0;
    acquire_spinlock(&cpus[cpu_id].sched.lock);
    
    if (p->state == RUNNING || p->state == RUNNABLE) {
        release_spinlock(&cpus[cpu_id].sched.lock);
        return false;
    } else if (p->state == SLEEPING || p->state == UNUSED) {
        p->state = RUNNABLE;
        _insert_into_list(&cpus[cpu_id].sched.queue, &p->schinfo.node);
        release_spinlock(&cpus[cpu_id].sched.lock);
        return true;
    } else {
        PANIC();
        return false;
    }
}

static void update_this_state(enum procstate new_state)
{
    // 更新当前进程状态，并根据需要修改调度队列
    auto this = thisproc();
    this->state = new_state;
    
    // 如果新状态是RUNNABLE，将进程加入调度队列
    // 但是不要将idle进程加入队列
    if (new_state == RUNNABLE && !this->idle) {
        _insert_into_list(&cpus[cpuid()].sched.queue, &this->schinfo.node);
    }
    // 如果是SLEEPING或ZOMBIE，进程已经不在队列中了
}

static Proc *pick_next()
{
    // 选择下一个要运行的进程，如果没有可运行进程则返回idle
    auto sched = &cpus[cpuid()].sched;
    
    // 如果调度队列不为空，从队列头部取出一个进程
    if (!_empty_list(&sched->queue)) {
        ListNode *node = sched->queue.next;
        _detach_from_list(node);
        return container_of(node, Proc, schinfo.node);
    }
    
    // 否则返回idle进程
    return sched->idle;
}

static void update_this_proc(Proc *p)
{
    // 更新thisproc为选中的进程
    cpus[cpuid()].sched.thisproc = p;
}

// A simple scheduler.
// You are allowed to replace it with whatever you like.
// call with sched_lock
void sched(enum procstate new_state)
{
    auto this = thisproc();
    ASSERT(this->state == RUNNING);
    update_this_state(new_state);
    auto next = pick_next();
    update_this_proc(next);
    ASSERT(next->state == RUNNABLE);
    next->state = RUNNING;
    if (next != this) {
        swtch(next->kcontext, &this->kcontext);
    }
    release_sched_lock();
}

u64 proc_entry(void (*entry)(u64), u64 arg)
{
    release_sched_lock();
    set_return_addr(entry);
    return arg;
}
