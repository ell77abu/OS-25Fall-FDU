#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/sched.h>
#include <aarch64/mmu.h>
#include <common/list.h>
#include <common/string.h>
#include <kernel/printk.h>
#include <common/spinlock.h>

Proc root_proc;
static SpinLock ptree_lock;  // 进程树锁
static int next_pid = 1;  // 下一个可用的PID

// PID回收池：存储可重用的PID
#define MAX_PID_POOL 1024
static int pid_pool[MAX_PID_POOL];
static int pid_pool_cnt = 0;  // 当前池中的PID数量

// 分配pid
static int alloc_pid()
{
    acquire_spinlock(&ptree_lock);
    int pid;
    

    if (pid_pool_cnt > 0) {     // 从回收池获取PID
        pid = pid_pool[--pid_pool_cnt];
    } else {
        pid = next_pid++;        // 分配新的PID
    }
    
    release_spinlock(&ptree_lock);
    return pid;
}

// 回收pid
static void free_pid(int pid)
{
    acquire_spinlock(&ptree_lock);
    
    // 将pid加入回收池（如果池未满）
    if (pid_pool_cnt < MAX_PID_POOL) {
        pid_pool[pid_pool_cnt++] = pid;
    }
    // 如果池已满，丢失pid
    
    release_spinlock(&ptree_lock);
}

void kernel_entry();
void proc_entry();
void proc_entry_trampoline();

// init_kproc initializes the kernel process
// NOTE: should call after kinit
void init_kproc()
{
 
    init_spinlock(&ptree_lock);
    
    init_proc(&root_proc);
    root_proc.parent = &root_proc;
    start_proc(&root_proc, kernel_entry, 123456);
}



void init_proc(Proc *p)
{
    // 进程初始化，分配kstack和pid
    
    int pid = alloc_pid();       // 先分配 pid，避免 memset 后出现 pid=0 的情况
    
    memset(p, 0, sizeof(Proc));
    p->pid = pid;                // 恢复pid
    
    // 分配内核栈
    p->kstack = kalloc_page();
    ASSERT(p->kstack != NULL);
    
    p->state = UNUSED;
    p->killed = false;
    p->idle = false;
    p->exitcode = 0;
    p->parent = NULL;
    
    init_sem(&p->childexit, 0);
    init_list_node(&p->children);
    init_list_node(&p->ptnode);
    init_schinfo(&p->schinfo);
    
    // 初始化内核上下文 在栈顶
    p->kcontext = (KernelContext *)((u64)p->kstack + PAGE_SIZE - sizeof(KernelContext));
    memset(p->kcontext, 0, sizeof(KernelContext));
    
    p->ucontext = NULL;
    
    // 初始化页目录
    init_pgdir(&p->pgdir);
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
    // 需要锁定进程树
    acquire_spinlock(&ptree_lock);
    ASSERT(proc->parent == NULL);
    proc->parent = thisproc();
    _insert_into_list(&proc->parent->children, &proc->ptnode);
    release_spinlock(&ptree_lock);
}

int start_proc(Proc *p, void (*entry)(u64), u64 arg)
{
    // 启动进程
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
    p->kcontext->x20 = arg;          // 参数
    
    // 设置栈指针：指向kcontext下方（栈向下增长）
    p->kcontext->sp = (u64)p->kcontext;
    
    // 3. 激活进程并返回pid
    activate_proc(p);
    return p->pid;
}

int wait(int *exitcode)
{
    // 等待子进程退出
    while (1) {
        // 检查是否有子进程
        acquire_spinlock(&ptree_lock);
        bool has_children = !_empty_list(&thisproc()->children);
        
        if (!has_children) {
            release_spinlock(&ptree_lock);
            return -1;
        }
        
        // 查找ZOMBIE状态的子进程
        Proc *zombie_child = NULL;
        for (ListNode *node = thisproc()->children.next; 
             node != &thisproc()->children; 
             node = node->next) {
            Proc *child = container_of(node, Proc, ptnode);
            if (is_zombie(child)) {
                zombie_child = child;
                break;
            }
        }
        
        if (zombie_child) {
            int pid = zombie_child->pid;
            if (exitcode)
                *exitcode = zombie_child->exitcode;
            
            _detach_from_list(&zombie_child->ptnode);
            release_spinlock(&ptree_lock);
            
            // 释放进程
            kfree_page(zombie_child->kstack);
            kfree(zombie_child);
            
            // 回收pid
            free_pid(pid);
            
            return pid;
        }
        
        release_spinlock(&ptree_lock);
        
        // 等待childexit信号量
        wait_sem(&thisproc()->childexit);
    }
}

NO_RETURN void exit(int code)
{
    // 进程退出
    auto this = thisproc();
    
    this->exitcode = code;      // 退出码
    
    // 清理资源 
    // 释放页目录
    free_pgdir(&this->pgdir);
    
    // 将所有子进程转移给root_proc
    acquire_spinlock(&ptree_lock);
    while (!_empty_list(&this->children)) {
        ListNode *node = this->children.next;
        Proc *child = container_of(node, Proc, ptnode);
        
        // 从当前进程的children列表中移除
        _detach_from_list(&child->ptnode);
        
        // 设置父进程为root_proc
        child->parent = &root_proc;
        _insert_into_list(&root_proc.children, &child->ptnode);
        
        // 若子进程为zombie，通知root_proc
        if (is_zombie(child)) {
            post_sem(&root_proc.childexit);
        }
    }
    
    // 通知父进程
    post_sem(&this->parent->childexit);
    
    release_spinlock(&ptree_lock);
    
    // 调度到ZOMBIE状态
    acquire_sched_lock();
    sched(ZOMBIE);
    
    PANIC(); // SHOULD NOT REACH HERE！
}

// 递归遍历进程树查找指定pid的进程
static Proc *find_proc_by_pid(Proc *root, int pid)
{
    if (root->pid == pid && !is_unused(root)) {
        return root;
    }
        
    for (ListNode *node = root->children.next; 
         node != &root->children; 
         node = node->next) {
        Proc *child = container_of(node, Proc, ptnode);
        Proc *found = find_proc_by_pid(child, pid);
        if (found != NULL) {
            return found;
        }
    }
    
    return NULL;
}

int kill(int pid)
{
    // TODO:
    // Set the killed flag of the proc to true and return 0.
    // Return -1 if the pid is invalid (proc not found).
    
    acquire_spinlock(&ptree_lock);
    
    // 从 root_proc 开始遍历整个进程树
    Proc *target = find_proc_by_pid(&root_proc, pid);
    
    if (target == NULL) {
        release_spinlock(&ptree_lock);
        return -1;
    }
    
    // 设置 killed 标记
    target->killed = true;
    
    // 唤醒进程（如果在睡眠状态）
    activate_proc(target);
    
    release_spinlock(&ptree_lock);
    return 0;
}