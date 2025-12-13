#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/cpu.h>
#include <kernel/sched.h>
#include <aarch64/mmu.h>
#include <common/list.h>
#include <common/string.h>
#include <common/rc.h>
#include <kernel/printk.h>

// 根进程（所有进程的祖先）
Proc root_proc;
// 进程ID分配器
int pid = 0, pid_limit = 65536;

// 进程引用计数
RefCount proc_count;

// Lock for modification on the proc tree
static SpinLock proc_lock;

void kernel_entry();
void proc_entry(void (*entry)(u64), u64 arg);

// init_kproc initializes the kernel process
// NOTE: should call after kinit
void init_kproc()
{
    // TODO:
    // 1. init global resources (e.g. locks, semaphores)
    // 2. init the root_proc (finished)

    // 初始化进程引用计数
    init_rc(&proc_count);
    // 初始化进程树锁
    init_spinlock(&proc_lock);

    // 初始化根进程
    init_proc(&root_proc);
    root_proc.parent = &root_proc;  // 根进程的父进程指向自己
    start_proc(&root_proc, kernel_entry, 123456);
}

// 分配进程ID
int alloc_pid()
{
    int _pid = ++pid;
    return _pid;
}

// 初始化进程结构
void init_proc(Proc *p)
{
    // TODO:
    // setup the Proc with kstack and pid allocated
    // NOTE: be careful of concurrency

    // 清空内存以避免意外值
    memset(p, 0, sizeof(Proc));
    acquire_spinlock(&proc_lock);

    // 分配进程ID
    p->pid = alloc_pid();

    // 初始化成员
    init_list_node(&p->ptnode);      // 进程树节点
    init_list_node(&p->children);    // 子进程链表
    init_sem(&p->childexit, 0);      // 子进程退出信号量
    init_schinfo(&p->schinfo);       // 调度信息
    init_pgdir(&p->pgdir);           // 页表目录

    // 分配内核栈页
    p->kstack = kalloc_page();
    // 用户上下文位于栈顶
    p->ucontext = (p->kstack + PAGE_SIZE - sizeof(UserContext));
    // 内核上下文位于用户上下文下方
    p->kcontext = (p->kstack + PAGE_SIZE - sizeof(UserContext) -
                   sizeof(KernelContext));

    ASSERT(p->killed == 0);
    release_spinlock(&proc_lock);
}

// 创建新进程
Proc *create_proc()
{
    Proc *p = kalloc(sizeof(Proc));
    init_proc(p);
    return p;
}

// 遍历子进程列表并输出，用于调试
void __walk_child_list(ListNode *children)
{
    ListNode *current = children->next;
    if (current == children) {
        printk("No child! \n");
        return;
    }

    do {
        Proc *current_proc = container_of(current, Proc, ptnode);
        printk("Proc{pid=%d, state=%d}, ", current_proc->pid,
               current_proc->state);
        current = current->next;
    } while (current != children);

    printk("\n");
}

// 将进程的父进程设置为当前进程
void set_parent_to_this(Proc *proc)
{
    // TODO: set the parent of proc to thisproc
    // NOTE: maybe you need to lock the process tree
    // NOTE: it's ensured that the old proc->parent = NULL

    ASSERT(proc->parent == NULL);
    Proc *this = thisproc();

    acquire_spinlock(&proc_lock);
    proc->parent = this;
    _insert_into_list(&this->children, &proc->ptnode);
    release_spinlock(&proc_lock);
}

// 启动进程
int start_proc(Proc *p, void (*entry)(u64), u64 arg)
{
    // TODO:
    // 1. set the parent to root_proc if NULL
    // 2. setup the kcontext to make the proc start with proc_entry(entry, arg)
    // 3. activate the proc and return its pid
    // NOTE: be careful of concurrency

    // printk("Start proc called for Proc{pid=%d}\n", p->pid);
    if (p->parent == NULL) {
        acquire_spinlock(&proc_lock);
        p->parent = &root_proc;
        _insert_into_list(&root_proc.children, &p->ptnode);
        release_spinlock(&proc_lock);
    }

    // 设置入口函数的第一个参数（存储在 x0）
    p->kcontext->x0 = (u64)entry;
    // 设置第二个参数
    p->kcontext->x1 = (u64)arg;
    // 设置跳转地址（链接寄存器）
    p->kcontext->lr = &proc_entry;

    // 增加进程引用计数
    increment_rc(&proc_count);
    // 激活进程（加入调度队列）
    activate_proc(p);
    return p->pid;
}

// 回收进程资源
void recycle_proc(Proc *proc)
{
    // 释放内核栈页
    kfree_page(proc->kstack);

    // 释放进程结构体本身
    kfree(proc);
}

// 等待子进程退出
int wait(int *exitcode)
{
    // TODO:
    // 1. return -1 if no children
    // 2. wait for childexit
    // 3. if any child exits, clean it up and return its pid and exitcode
    // NOTE: be careful of concurrency

    Proc *this = thisproc();

    acquire_spinlock(&proc_lock);
    ListNode *child = &this->children;
    // 没有子进程
    if (child->next == child) {
        release_spinlock(&proc_lock);
        return -1;
    }
    release_spinlock(&proc_lock);

    // printk("Proc{pid=%d} waiting for children. \n", this->pid);
    // 等待子进程退出信号量
    if(!wait_sem(&this->childexit)){
        // Proc killed, return directly
        return -1;
    }
    // printk("Proc{pid=%d} got sem signal, sem val=%d. \n", this->pid, this->childexit.val);

    acquire_spinlock(&proc_lock);
    // 移动到第一个子进程（this->children 是占位符）
    child = child->next;
    while (child != &this->children) {
        Proc *child_proc = container_of(child, Proc, ptnode);
        // `is_zombie` 会等待 sched_lock，确保 `sched` 已完成
        if (is_zombie(child_proc)) {
            *exitcode = child_proc->exitcode;
            int child_pid = child_proc->pid;

            // 回收子进程
            _detach_from_list(&child_proc->ptnode);
            recycle_proc(child_proc);
            release_spinlock(&proc_lock);
            return child_pid;
        }

        child = child->next;
    }

    release_spinlock(&proc_lock);
    printk("WARNING: No zombie child found for pid %d, must be something wrong.\n",
           this->pid);
    return -1;
}

// 退出进程（不返回）
NO_RETURN void exit(int code)
{
    // TODO:
    // 1. set the exitcode
    // 2. clean up the resources
    // 3. transfer children to the root_proc, and notify the root_proc if there is zombie
    // 4. sched(ZOMBIE)
    // NOTE: be careful of concurrency

    Proc *this = thisproc();
    decrement_rc(&proc_count);

    this->exitcode = code;
    acquire_spinlock(&proc_lock);
    
    // 通知父进程子进程退出
    // printk("CPU %d: Proc with pid %d posted exit sem to parent %d. \n", cpuid(), this->pid, this->parent->pid);
    post_sem(&this->parent->childexit);
    // 释放页表目录
    free_pgdir(&this->pgdir);

    ListNode *start_node = &this->children;
    // 如果有子进程，将它们转移给 root_proc
    if (start_node->next != start_node) {
        ListNode *child = start_node->next;

        while (child != start_node) {
            Proc *child_proc = container_of(child, Proc, ptnode);
            child = child->next;

            _detach_from_list(&child_proc->ptnode);
            child_proc->parent = &root_proc;
            _insert_into_list(&root_proc.children, &child_proc->ptnode);

            // 如果子进程是僵尸状态，通知 root_proc 清理
            if (is_zombie(child_proc)) {
                post_sem(&root_proc.childexit);
            }
        }
    }

    // 获取调度锁并切换为 ZOMBIE 状态
    acquire_sched_lock();
    release_spinlock(&proc_lock);
    sched(ZOMBIE);
}

// 在进程树中查找指定 pid 的进程（递归搜索）
Proc *find_proc(Proc *root, int pid)
{
    if (root->pid == pid) {
        return root;
    }

    // 没有子进程
    if (&root->children == root->children.next) {
        return NULL;
    }

    ListNode *current = root->children.next;
    do {
        Proc *current_proc = container_of(current, Proc, ptnode);

        if (current_proc->pid == pid) {
            return current_proc;
        }

        // 递归搜索子进程
        Proc *child_search = find_proc(current_proc, pid);
        if (child_search != NULL) {
            return child_search;
        }

        current = current->next;
    } while (current != &root->children);

    return NULL;
}

// 杀死指定进程
int kill(int pid)
{
    // TODO:
    // Set the killed flag of the proc to true and return 0.
    // Return -1 if the pid is invalid (proc not found).

    acquire_spinlock(&proc_lock);
    Proc *proc = find_proc(&root_proc, pid);

    // 进程未找到
    if (proc == NULL) {
        release_spinlock(&proc_lock);
        return -1;
    }

    // 进程状态为 UNUSED，无法杀死
    if(proc->state == UNUSED){
        return -1;
    }

    // 设置 killed 标志并使用 alert_proc 唤醒进程
    proc->killed = true;
    alert_proc(proc);
    release_spinlock(&proc_lock);
    // printk("Killing proc %d with state %d. \n", proc->pid, proc->state);
    return 0;
}