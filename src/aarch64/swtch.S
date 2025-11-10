// 内核上下文切换函数
// x0: new_ctx (新上下文指针)
// x1: old_ctx_addr (保存旧上下文指针的地址)

// Proc Entry Trampoline: 用于新进程启动
// 调用 proc_entry(x19, x20)
.globl proc_entry_trampoline
proc_entry_trampoline:
    mov x0, x19      // x0 = entry (函数指针)
    mov x1, x20      // x1 = arg (参数)
    bl proc_entry
    b .              // proc_entry 不应返回，无限循环以防万一

.globl swtch
swtch:
    // 1. 保存旧上下文
    ldr x9, [x1]    // x9 = *old_ctx_addr (旧 KernelContext 地址)
    
    // 保存 Callee-Saved 寄存器 (x19-x30)
    stp x19, x20, [x9, #(0 * 16)]
    stp x21, x22, [x9, #(1 * 16)]
    stp x23, x24, [x9, #(2 * 16)]
    stp x25, x26, [x9, #(3 * 16)]
    stp x27, x28, [x9, #(4 * 16)]
    stp x29, x30, [x9, #(5 * 16)]
    
    // 保存栈指针 (sp, 偏移 12 * 8 = 96)
    mov x10, sp
    str x10, [x9, #(96)]
    
    // 2. 恢复新上下文
    // 从 x0 (new_ctx) 恢复 Callee-Saved 寄存器
    ldp x19, x20, [x0, #(0 * 16)]
    ldp x21, x22, [x0, #(1 * 16)]
    ldp x23, x24, [x0, #(2 * 16)]
    ldp x25, x26, [x0, #(3 * 16)]
    ldp x27, x28, [x0, #(4 * 16)]
    ldp x29, x30, [x0, #(5 * 16)]
    
    // 恢复栈指针 (sp)
    ldr x10, [x0, #(96)]
    mov sp, x10
    
    ret