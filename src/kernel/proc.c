#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/cpu.h>
#include <kernel/sched.h>
#include <aarch64/mmu.h>
#include <common/list.h>
#include <common/string.h>
#include <common/rc.h>
#include <kernel/printk.h>

Proc root_proc;
int pid = 0, pid_limit = 65536;

RefCount proc_count;  // 进程计数器

void kernel_entry();
void proc_entry();
void proc_entry_wrapper();

// init_kproc initializes the kernel process
// NOTE: should call after kinit
static SpinLock pid_lock;       // pid分配锁
static int pid_allocator = 0;   // pid分配器

static SpinLock ptree_lock;     // 进程树锁

void init_kproc()       // 初始化内核进程相关全局资源
{
    // ~TODO:
    // 1. init global resources (e.g. locks, semaphores)
    // 2. init the root_proc (finished)

    init_rc(&proc_count); 

    // 初始化两个自旋锁
    init_spinlock(&pid_lock);       
    init_spinlock(&ptree_lock);


    // 初始化 root_proc
    init_proc(&root_proc);
    root_proc.parent = &root_proc;                      // 根进程的父进程指向自己
    start_proc(&root_proc, kernel_entry, 123456);       // 启动根进程 
}

void init_proc(Proc *p)
{
    // ~TODO:
    // setup the Proc with kstack and pid allocated
    // NOTE: be careful of concurrency

    // 清零进程结构
    memset(p, 0, sizeof(Proc));
    
    // 分配 pid (需要加pid锁保护)
    acquire_spinlock(&pid_lock);
    p->pid = pid_allocator++;
    release_spinlock(&pid_lock);
    
    // 初始化各个组件
    init_schinfo(&p->schinfo);      // 初始化调度信息
    init_sem(&p->childexit, 0);     // 初始化子进程退出信号量
    init_list_node(&p->children);
    init_list_node(&p->ptnode);     // 初始化子进程列表
    
    // 设置初始状态成员
    p->state = UNUSED;
    p->idle = false;
    p->killed = false;
    p->parent = NULL;
   
    p->kstack = kalloc_page();       // 分配内核栈

    // 上下文
    // // 6. 设置上下文指针（修正计算）
    // u64 stack_top = (u64)p->kstack + PAGE_SIZE;
    // p->kcontext = (KernelContext *)(stack_top - sizeof(KernelContext));
    // p->ucontext = (UserContext *)(stack_top - sizeof(KernelContext) - sizeof(UserContext));
    p->kcontext = (KernelContext *)((u64)p->kstack + 4096 - sizeof(KernelContext));
    p->ucontext = (p->kstack + PAGE_SIZE - sizeof(KernelContext) - sizeof(UserContext));
    // 初始化上下文内存
    memset(p->kcontext, 0, sizeof(KernelContext));
    memset(p->ucontext, 0, sizeof(UserContext));
}

Proc *create_proc()
{
    Proc *p = kalloc(sizeof(Proc));
    init_proc(p);
    return p;
}

void set_parent_to_this(Proc *proc)
{
    // TODO: set the parent of proc to thisproc
    // NOTE: maybe you need to lock the process tree
    // NOTE: it's ensured that the old proc->parent = NULL

    ASSERT(proc->parent == NULL);
    auto this = thisproc();
    
    acquire_spinlock(&ptree_lock);                                    // 锁定进程树
    proc->parent = this;                                    // 设置父进程
    _insert_into_list(&this->children, &proc->ptnode);      // 将进程加入父进程的子进程列表
    release_spinlock(&ptree_lock);                          // 解锁进程树
}

int start_proc(Proc *p, void (*entry)(u64), u64 arg)
{
    // TODO:
    // 1. set the parent to root_proc if NULL
    // 2. setup the kcontext to make the proc start with proc_entry(entry, arg)
    // 3. activate the proc and return its pid
    // NOTE: be careful of concurrency

    // 1. 如果父进程为空，设置为 root_proc
    if (p->parent == NULL) {
        acquire_spinlock(&ptree_lock);
        p->parent = &root_proc;
        _insert_into_list(&root_proc.children, &p->ptnode);
        release_spinlock(&ptree_lock);
    }

    p->kcontext->x0 = (u64)entry;
    p->kcontext->x1 = (u64)arg;                     // 
    p->kcontext->lr = (u64)proc_entry_wrapper;      // 设置返回地址为 proc_entry_wrapper

    // 3. activate the proc and return its pid
    increment_rc(&proc_count);
    // 激活进程
    activate_proc(p);
    return p->pid;
}

int wait(int *exitcode)
{
    // TODO:
    // 1. return -1 if no children
    // 2. wait for childexit
    // 3. if any child exits, clean it up and return its pid and exitcode
    // NOTE: be careful of concurrency

    auto this = thisproc();
    
    acquire_spinlock(&ptree_lock);
    bool has_children = !_empty_list(&this->children);      // 检查是否有子进程
    ListNode* child = &this->children;
    if (!has_children) {        // 有子进程
        release_spinlock(&ptree_lock);      
        return -1;
    }
    release_spinlock(&ptree_lock);

    
    wait_sem(&this->childexit);         // 等待子进程退出信号（可能被多个子进程同时post）

    acquire_spinlock(&ptree_lock);      // 查找并清理已退出的子进程   
    child = child->next;                // 孩，移动
    while (child != &this->children)
    {
        Proc* child_proc = container_of(child, Proc, ptnode);
        if(is_zombie(child_proc)){
            *exitcode = child_proc->exitcode;
            int child_pid = child_proc->pid;

            // Recycle child
            _detach_from_list(&child_proc->ptnode);
            // recycle proc child
            kfree_page(child_proc->kstack);
            kfree(child_proc);

            release_spinlock(&ptree_lock);
            return child_pid;
        }

        child = child->next;
    }

    release_spinlock(&ptree_lock);
    // printk("WARNING: No zombie child found for pid %d, must be something wrong.\n", this->pid);
    return -1;
}

NO_RETURN void exit(int code)
{
    // TODO:
    // 1. set the exitcode
    // 2. clean up the resources
    // 3. transfer children to the root_proc, and notify the root_proc if there is zombie
    // 4. sched(ZOMBIE)
    // NOTE: be careful of concurrency

    
    auto this = thisproc();
    decrement_rc(&proc_count);

    // 设置退出码
    this->exitcode = code;

    acquire_spinlock(&ptree_lock);
    post_sem(&this->parent->childexit);

    ListNode* start_node = &this->children;
    if(start_node->next != start_node){
        ListNode* child = start_node->next;

        while (child != start_node)
        {
            Proc* child_proc = container_of(child, Proc, ptnode);
            child = child->next;

            _detach_from_list(&child_proc->ptnode);
            child_proc->parent = &root_proc;
            _insert_into_list(&root_proc.children, &child_proc->ptnode);

            // Notify root_proc to clean up if child is zombie
            if(is_zombie(child_proc)){
                post_sem(&root_proc.childexit);
            }
        }
    }

    acquire_sched_lock();
    release_spinlock(&ptree_lock);
    sched(ZOMBIE);

    PANIC(); // should not reach here
}
