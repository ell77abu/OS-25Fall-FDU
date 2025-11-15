#include <aarch64/trap.h>
#include <aarch64/intrinsic.h>
#include <kernel/sched.h>
#include <kernel/printk.h>
#include <driver/interrupt.h>
#include <kernel/proc.h>
#include <kernel/syscall.h>

// 用于 trap_return 获取当前进程的 UserContext
UserContext *get_user_context_ptr()
{
    Proc *p = thisproc();
    if (p == NULL || p->ucontext == NULL) {
        printk("BUG: get_user_context_ptr: p=%p, ucontext=%p\n", 
               p, p ? p->ucontext : NULL);
        PANIC();
    }
    
    
    return p->ucontext;
}

void trap_global_handler(UserContext *context)
{
    Proc *p = thisproc();
    if (p == NULL) {
        printk("trap_global_handler: thisproc() is NULL!\n");
        PANIC();
    }
    p->ucontext = context;

    u64 esr = arch_get_esr();
    u64 ec = esr >> ESR_EC_SHIFT;
    u64 iss = esr & ESR_ISS_MASK;
    u64 ir = esr & ESR_IR_MASK;

    (void)iss;

    arch_reset_esr();

    switch (ec) {
    case ESR_EC_UNKNOWN: {
        if (ir)
            PANIC();
        else
            interrupt_global_handler();
    } break;
    case ESR_EC_SVC64: {
        syscall_entry(context);
    } break;
    case ESR_EC_IABORT_EL0:
    case ESR_EC_IABORT_EL1:
    case ESR_EC_DABORT_EL0:
    case ESR_EC_DABORT_EL1: {
        u64 far = arch_get_far();
        u64 elr = arch_get_elr();
        printk("Page fault at 0x%llx, elr=0x%llx, ec=0x%llx, esr=0x%llx, pid=%d\n", 
               far, elr, ec, esr, thisproc()->pid);
        PANIC();
    } break;
    default: {
        printk("Unknwon exception %llu\n", ec);
        PANIC();
    }
    }

    // TODO: stop killed process while returning to user space
    // 检查当前进程是否有 killed 标记且即将返回到用户态
    // context->spsr & 0xF == 0 表示从 EL0（用户态）进入，将返回到 EL0
    if (thisproc()->killed && (context->spsr & 0xF) == 0) {
        exit(-1);
    }
}

NO_RETURN void trap_error_handler(u64 type)
{
    printk("Unknown trap type %llu\n", type);
    PANIC();
}
