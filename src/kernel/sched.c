#include <kernel/sched.h>
#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/printk.h>
#include <aarch64/intrinsic.h>
#include <kernel/cpu.h>
#include <common/rbtree.h>
#include <common/string.h>
#include <common/rc.h>

extern bool panic_flag;
extern RefCount proc_count;     // 进程计数器

extern void swtch(KernelContext *new_ctx, KernelContext **old_ctx);

// static ListNode *runnable_queue = NULL;
static SpinLock sched_lock;

struct KernelContext idle_kcontext[NCPU];

void init_sched()
{
    // 1. 初始化调度器锁
    init_spinlock(&sched_lock);
    
    // 2. 初始化每个 CPU 的调度器信息
    for (int i = 0; i < NCPU; i++) {
       
        init_list_node(&cpus[i].sched.runnable_queue);           // 初始化就绪队列
    
        cpus[i].sched.idle_proc = kalloc(sizeof(Proc));      // 为每个 CPU 创建 idle 进程
        
        // 初始化 idle 进程
        Proc *idle = cpus[i].sched.idle_proc;
        memset(idle, 0, sizeof(Proc));
        idle->state = RUNNABLE;
        idle->idle = true;
        idle->pid = -1;
        init_schinfo(&idle->schinfo);
    
        cpus[i].sched.this_proc = idle;          // 设置当前进程为 idle 进程
    }
}

Proc *thisproc()
{
    // ~TODO: return current process
    // 可以不加锁
    return cpus[cpuid()].sched.this_proc;
}

void init_schinfo(struct schinfo *p)
{
    // ~TODO: initialize your customized schinfo for every newly-created process
    // 初始化调度队列节点(链表节点)
    init_list_node(&p->rq); 
}

void acquire_sched_lock()
{   
    // ~TODO: acquire the sched_lock if need
    acquire_spinlock(&sched_lock);
}

void release_sched_lock()
{   
    // ~TODO: release the sched_lock if need
    release_spinlock(&sched_lock);
}

bool is_zombie(Proc *p)     // 判断是否为僵尸进程
{
    bool r;
    acquire_sched_lock();
    r = p->state == ZOMBIE;
    release_sched_lock();
    return r;
}

bool activate_proc(Proc *p)
{
    // TODO:
    // if the proc->state is RUNNING/RUNNABLE, do nothing
    // if the proc->state if SLEEPING/UNUSED, set the process state to RUNNABLE and add it to the sched queue
    // else: panic

    acquire_sched_lock();
    
    if (p->state == RUNNING || p->state == RUNNABLE) {      // 已经在运行/就绪：什么也不做
        release_sched_lock();
        return false;
    }
    
    if (p->state == SLEEPING || p->state == UNUSED) {
        p->state = RUNNABLE;                                // 设置为就绪状态
        _insert_into_list(&cpus[cpuid()].sched.runnable_queue, &p->schinfo.rq);
        release_sched_lock();
        return true;
    }
    
    // 其他状态（如 ZOMBIE）不应该被激活
    PANIC();
    release_sched_lock();
    return false;
}


static void update_this_state(enum procstate new_state)
{
    // ~TODO: if you use template sched function, you should implement this routinue
    // update the state of current process to new_state, and modify the sched queue if necessary

    Proc* this = thisproc();
    // enum procstate prev_state = this->state;
    
    // 更新进程状态
    this->state = new_state;

    // 根据新状态修改调度队列：
    if (this->idle) {   // 禁止 idle 进程插入调度队列
        return;
    }
    if (new_state == RUNNABLE) {
        _insert_into_list(&cpus[cpuid()].sched.runnable_queue, &this->schinfo.rq);
    }
    // 如果是 SLEEPING 或 ZOMBIE，从就绪队列中移除（如果在队列中）
    // 注意：进程可能不在队列中，因为它当前正在运行
}

static Proc *pick_next()    // 从调度队列中选择下一个进程
{
    // ~TODO: if using template sched function, you should implement this routinue
    // choose the next process to run, and return idle if no runnable process

    auto sched = &cpus[cpuid()].sched;
    ListNode *local_runnable_queue = &sched->runnable_queue;        // 从当前 CPU 的本地就绪队列中选择
    
    // 如果就绪队列为空，返回 idle 进程
    if (_empty_list(local_runnable_queue)) {
        return sched->idle_proc;
    }
    
    // 从就绪队列头部取出一个进程
    Proc* node = sched->runnable_queue.next;
    _detach_from_list(node);
    
    // 从 schinfo 节点获取包含它的 Proc 结构
    Proc *next = container_of(node, Proc, schinfo.rq);
    
    return next;// 当前 CPU 运行的进程
}

static void update_this_proc(Proc *p)   // 把当前进程设置为刚刚挑选的进程
{
    // reset_clock(1000);      // 重置时钟中断计数器
    cpus[cpuid()].sched.this_proc = p;
}

// A simple scheduler.
// You are allowed to replace it with whatever you like.
// call with sched_lock

void sched(enum procstate new_state)    // 核心函数：调度器
{
    // 1. 更新寄存器状态
    // 2. 请求调度器调度到其他进程（下一个？）
    auto this = thisproc();
    ASSERT(this->state == RUNNING); // 当前进程必须是运行状态
    update_this_state(new_state);   // list process状态更新为new_state
    // 如果是sleeping或zombie状态，则不应在调度队列中（会被从调度队列中移除） 

    auto next = pick_next();        // 选择下一个进程
    update_this_proc(next);         // 设置当前进程为下一个进程
    ASSERT(next);                   // 下一个进程不能为null 因为它要么是实际进程，要么是 idle 进程

    ASSERT(next->state == RUNNABLE);// 下一个（已经是当前）进程必须是就绪状态
    next->state = RUNNING;          // 设置为运行状态
    if (next != this) {
        swtch(next->kcontext, &this->kcontext);     // 切换内核上下文
    }
    release_sched_lock();   // 释放调度锁
}   

u64 proc_entry(void (*entry)(u64), u64 arg)     // 统一入口函数
{
    release_sched_lock();
    set_return_addr(entry);     // 通过修改返回地址，跳转到
    return arg;
}
