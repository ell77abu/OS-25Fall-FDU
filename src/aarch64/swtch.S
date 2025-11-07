// Do kernel-mode context switch
// x0 (first parameter): new context ptr
// x1 (second parameter): addr to save old context ptr

#define pushp(a, b) stp a, b, [sp, #-0x10]!
#define popp(a, b) ldp a, b, [sp], #0x10 

// proc_entry_trampoline: 用于新进程的入口
// 从x19, x20中获取参数，调用proc_entry
.globl proc_entry_trampoline
proc_entry_trampoline:
    mov x0, x19  // entry 
    mov x1, x20  // arg
    bl proc_entry
    // proc_entry 不应该返回，但以防万一
    b .

.globl swtch
swtch:
    // x0 = new_ctx (新进程的KernelContext指针)
    // x1 = &old_ctx (保存旧进程KernelContext指针的地址)
    
    // 从*old_ctx获取旧上下文的指针
    ldr x9, [x1]
    
    // 保存旧的上下文到*old_ctx指向的KernelContext
    // KernelContext结构：x19, x20, ..., x29, x30, sp
    stp x19, x20, [x9, #(0 * 16)]
    stp x21, x22, [x9, #(1 * 16)]
    stp x23, x24, [x9, #(2 * 16)]
    stp x25, x26, [x9, #(3 * 16)]
    stp x27, x28, [x9, #(4 * 16)]
    stp x29, x30, [x9, #(5 * 16)]
    
    // 保存栈指针
    mov x10, sp
    str x10, [x9, #(12 * 8)]  // sp在第13个位置
    
    // 恢复新的上下文从new_ctx
    // 恢复callee-saved寄存器
    ldp x19, x20, [x0, #(0 * 16)]
    ldp x21, x22, [x0, #(1 * 16)]
    ldp x23, x24, [x0, #(2 * 16)]
    ldp x25, x26, [x0, #(3 * 16)]
    ldp x27, x28, [x0, #(4 * 16)]
    ldp x29, x30, [x0, #(5 * 16)]
    
    // 恢复栈指针
    ldr x10, [x0, #(12 * 8)]
    mov sp, x10
    
    ret
