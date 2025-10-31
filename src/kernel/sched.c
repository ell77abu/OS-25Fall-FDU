#include <kernel/sched.h>
#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/printk.h>
#include <aarch64/intrinsic.h>
#include <kernel/cpu.h>
#include <common/rbtree.h>
#include <common/string.h>

extern bool panic_flag;

extern void swtch(KernelContext *new_ctx, KernelContext **old_ctx);

static SpinLock sched_lock;

void init_sched()
{
    // 1. 初始化调度器锁
    init_spinlock(&sched_lock);
    
    // 2. 初始化每个 CPU 的调度器信息
    for (int i = 0; i < NCPU; i++) {
        // 初始化就绪队列
        init_list_node(&cpus[i].sched.queue);
        
        // 为每个 CPU 创建 idle 进程
        cpus[i].sched.idle = kalloc(sizeof(Proc));
        
        // 初始化 idle 进程
        Proc *idle = cpus[i].sched.idle;
        memset(idle, 0, sizeof(Proc));
        idle->state = RUNNABLE;
        idle->idle = true;
        idle->pid = -1;
        init_schinfo(&idle->schinfo);
        
        // 设置当前进程为 idle
        cpus[i].sched.thisproc = idle;
    }
}

Proc *thisproc()
{
    return cpus[cpuid()].sched.thisproc;
}

void init_schinfo(struct schinfo *p)
{
    // 初始化调度队列节点
    init_list_node(&p->rq);
}

void acquire_sched_lock()
{
    acquire_spinlock(&sched_lock);
}

void release_sched_lock()
{
    release_spinlock(&sched_lock);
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
    acquire_sched_lock();
    
    if (p->state == RUNNING || p->state == RUNNABLE) {
        // 已经在运行或就绪，什么也不做
        release_sched_lock();
        return true;
    }
    
    if (p->state == SLEEPING || p->state == UNUSED) {
        // 设置为就绪状态
        p->state = RUNNABLE;
        // 将进程加入到当前 CPU 的就绪队列
        _insert_into_list(&cpus[cpuid()].sched.queue, &p->schinfo.rq);
        release_sched_lock();
        return true;
    }
    
    // 其他状态（如 ZOMBIE）不应该被激活
    PANIC();
    return false;
}

static void update_this_state(enum procstate new_state)
{
    auto this = thisproc();
    
    // 更新进程状态
    this->state = new_state;
    
    // 如果新状态是 RUNNABLE，将进程加入就绪队列
    if (new_state == RUNNABLE) {
        _insert_into_list(&cpus[cpuid()].sched.queue, &this->schinfo.rq);
    }
    // 如果是 SLEEPING 或 ZOMBIE，从就绪队列中移除（如果在队列中）
    // 注意：进程可能不在队列中，因为它当前正在运行
}

static Proc *pick_next()
{
    auto sched = &cpus[cpuid()].sched;
    
    // 如果就绪队列为空，返回 idle 进程
    if (_empty_list(&sched->queue)) {
        return sched->idle;
    }
    
    // 从就绪队列头部取出一个进程
    auto node = sched->queue.next;
    _detach_from_list(node);
    
    // 从 schinfo 节点获取包含它的 Proc 结构
    Proc *next = container_of(node, Proc, schinfo.rq);
    
    return next;
}

static void update_this_proc(Proc *p)
{
    // 更新当前 CPU 的 thisproc 指针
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
