#include <kernel/syscall.h>
#include <kernel/sched.h>
#include <kernel/printk.h>
#include <common/sem.h>
#include <test/test.h>
#include <aarch64/intrinsic.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"

void *syscall_table[NR_SYSCALL] = {
    [0 ... NR_SYSCALL - 1] = NULL,
    [SYS_myreport] = (void *)syscall_myreport,
};

void syscall_entry(UserContext *context)
{
    // TODO
    // Invoke syscall_table[id] with args and set the return value.
    // id is stored in x8. args are stored in x0-x5. return value is stored in x0.
    // be sure to check the range of id. if id >= NR_SYSCALL, panic.
    
    // 从 x8 获取系统调用 id
    u64 id = context->x[8];
    
    // 检查 id 范围
    if (id >= NR_SYSCALL) {
        PANIC();
    }
    
    // 从 x0-x5 获取参数
    u64 arg0 = context->x[0];
    u64 arg1 = context->x[1];
    u64 arg2 = context->x[2];
    u64 arg3 = context->x[3];
    u64 arg4 = context->x[4];
    u64 arg5 = context->x[5];
    
    // 从系统调用表中获取函数指针
    u64 (*syscall)(u64, u64, u64, u64, u64, u64) = syscall_table[id];
    
    // 如果系统调用不存在，panic
    if (syscall == NULL) {
        PANIC();
    }
    
    // 调用系统调用并获取返回值
    u64 ret = syscall(arg0, arg1, arg2, arg3, arg4, arg5);
    
    // 将返回值保存到 x0
    context->x[0] = ret;
}

#pragma GCC diagnostic pop