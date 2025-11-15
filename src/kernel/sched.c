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

// 时间片大小（毫秒）
#define TIME_SLICE_MS 6

// 调度定时器处理函数
static void sched_timer_handler(struct timer *timer)
{
    // 时间片到期，进行抢占式调度
    (void)timer;

    // 获取调度锁并尝试调度
    acquire_sched_lock();
    auto schedinfo = &cpus[cpuid()].sched;
    auto current = thisproc();
    bool empty = _empty_list(&schedinfo->queue);

    // 如果当前CPU就绪队列非空，或者当前进程在运行（用于抢占），则执行一次调度
    if (!empty || (!current->idle && current->state == RUNNING)) {
        sched(RUNNABLE);
    } else {
        release_sched_lock();
        // 即使队列为空且运行idle，也要重新设置定时器，以便定期检查是否有新进程加入
        set_cpu_timer(timer);
    }
}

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
        
        // 初始化调度定时器
        cpus[i].sched.timer.elapse = TIME_SLICE_MS;
        cpus[i].sched.timer.handler = sched_timer_handler;
        cpus[i].sched.timer.data = 0;
        cpus[i].sched.timer.triggered = true;  // 初始状态：未在树中
    }
}

// 在当前CPU上启动调度tick（需要在CPU已上线后调用）
void start_sched_tick_on_this_cpu()
{
    // 确保当前CPU的sched.timer已初始化
    auto t = &cpus[cpuid()].sched.timer;
    if (t->triggered) {
        set_cpu_timer(t);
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

bool is_unused(Proc *p)
{
    bool r;
    acquire_sched_lock();
    r = p->state == UNUSED;
    release_sched_lock();
    return r;
}

bool activate_proc(Proc *p)
{
    // 激活进程：将SLEEPING/UNUSED状态的进程变为RUNNABLE并加入调度队列
    // 使用轮询策略分配到不同CPU，实现更好的负载均衡
    static int next_cpu = 0;
    int cpu_id;
    
    // 简单的轮询策略：循环选择CPU
    cpu_id = __sync_fetch_and_add(&next_cpu, 1) % NCPU;
    
    acquire_spinlock(&cpus[cpu_id].sched.lock);
    
    if (p->state == RUNNING || p->state == RUNNABLE) {
        release_spinlock(&cpus[cpu_id].sched.lock);
        return false;
    } else if (p->state == SLEEPING || p->state == UNUSED) {
        p->state = RUNNABLE;
        _insert_into_list(&cpus[cpu_id].sched.queue, &p->schinfo.node);
        release_spinlock(&cpus[cpu_id].sched.lock);
        return true;
    } else if (p->state == ZOMBIE) {
        // ZOMBIE状态的进程不做任何操作，直接返回false
        release_spinlock(&cpus[cpu_id].sched.lock);
        return false;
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
    
    // 如果新状态是RUNNABLE，使用负载均衡策略选择目标CPU
    // 不要将idle进程加入队列
    if (new_state == RUNNABLE && !this->idle) {
        // 轮询策略：进程被抢占后分配到不同CPU以实现负载均衡
        static int next_cpu_resched = 0;
        int target_cpu = __sync_fetch_and_add(&next_cpu_resched, 1) % NCPU;
        int current_cpu = cpuid();
        
        if (target_cpu == current_cpu) {
            // 目标CPU是当前CPU，直接加入队列
            _insert_into_list(&cpus[current_cpu].sched.queue, &this->schinfo.node);
        } else {
            // 跨CPU迁移：先释放当前锁，再获取目标锁
            release_spinlock(&cpus[current_cpu].sched.lock);
            acquire_spinlock(&cpus[target_cpu].sched.lock);
            _insert_into_list(&cpus[target_cpu].sched.queue, &this->schinfo.node);
            release_spinlock(&cpus[target_cpu].sched.lock);
            // 恢复当前锁以保持调用约定
            acquire_spinlock(&cpus[current_cpu].sched.lock);
        }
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
    
    // 如果当前进程带有 killed 标记，且 new_state 不为 ZOMBIE，则直接返回
    // 这确保被 killed 的进程不会进入睡眠等状态，而是尽快退出
    if (this->killed && new_state != ZOMBIE) {
        release_sched_lock();
        return;
    }
    
    update_this_state(new_state);
    auto next = pick_next();
    update_this_proc(next);
    ASSERT(next->state == RUNNABLE);
    next->state = RUNNING;
    
    // 重置调度定时器，为新进程分配时间片
    // triggered = false 表示定时器在树中，triggered = true 表示不在树中
    auto sched_timer = &cpus[cpuid()].sched.timer;
    
    // 先取消旧定时器（如果在树中）
    if (!sched_timer->triggered) {
        cancel_cpu_timer(sched_timer);
    }
    
    // 只有当新进程不是 idle 时才启动定时器
    if (!next->idle) {
        set_cpu_timer(sched_timer);
    }
    
    if (next != this) {
        attach_pgdir(&next->pgdir);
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
