#define pushp(a, b) stp a, b, [sp, #-0x10]!
#define popp(a, b) ldp a, b, [sp], #0x10 

/* `exception_vector.S` send all traps here. */
.global trap_entry
trap_entry:
    // 保存UserContext到栈
    // UserContext大小：31个x寄存器 + sp + elr + spsr = 34 * 8 = 272字节
    sub sp, sp, #(34 * 8)
    
    // 保存x0-x30
    stp x0, x1, [sp, #(0 * 16)]
    stp x2, x3, [sp, #(1 * 16)]
    stp x4, x5, [sp, #(2 * 16)]
    stp x6, x7, [sp, #(3 * 16)]
    stp x8, x9, [sp, #(4 * 16)]
    stp x10, x11, [sp, #(5 * 16)]
    stp x12, x13, [sp, #(6 * 16)]
    stp x14, x15, [sp, #(7 * 16)]
    stp x16, x17, [sp, #(8 * 16)]
    stp x18, x19, [sp, #(9 * 16)]
    stp x20, x21, [sp, #(10 * 16)]
    stp x22, x23, [sp, #(11 * 16)]
    stp x24, x25, [sp, #(12 * 16)]
    stp x26, x27, [sp, #(13 * 16)]
    stp x28, x29, [sp, #(14 * 16)]
    str x30, [sp, #(15 * 16)]
    
    // 保存sp_el0（用户栈指针）
    mrs x9, sp_el0
    str x9, [sp, #(31 * 8)]
    
    // 保存elr_el1（异常返回地址）
    mrs x9, elr_el1
    str x9, [sp, #(32 * 8)]
    
    // 保存spsr_el1（保存的程序状态）
    mrs x9, spsr_el1
    str x9, [sp, #(33 * 8)]
    
    // 调用trap_global_handler，参数是UserContext指针
    mov x0, sp
    bl trap_global_handler

    // 恢复UserContext（从栈）
    // 恢复spsr_el1
    ldr x9, [sp, #(33 * 8)]
    msr spsr_el1, x9
    
    // 恢复elr_el1
    ldr x9, [sp, #(32 * 8)]
    msr elr_el1, x9
    
    // 恢复sp_el0
    ldr x9, [sp, #(31 * 8)]
    msr sp_el0, x9
    
    // 恢复x0-x30
    ldp x0, x1, [sp, #(0 * 16)]
    ldp x2, x3, [sp, #(1 * 16)]
    ldp x4, x5, [sp, #(2 * 16)]
    ldp x6, x7, [sp, #(3 * 16)]
    ldp x8, x9, [sp, #(4 * 16)]
    ldp x10, x11, [sp, #(5 * 16)]
    ldp x12, x13, [sp, #(6 * 16)]
    ldp x14, x15, [sp, #(7 * 16)]
    ldp x16, x17, [sp, #(8 * 16)]
    ldp x18, x19, [sp, #(9 * 16)]
    ldp x20, x21, [sp, #(10 * 16)]
    ldp x22, x23, [sp, #(11 * 16)]
    ldp x24, x25, [sp, #(12 * 16)]
    ldp x26, x27, [sp, #(13 * 16)]
    ldp x28, x29, [sp, #(14 * 16)]
    ldr x30, [sp, #(15 * 16)]
    
    // 恢复栈指针
    add sp, sp, #(34 * 8)
    
    eret

// 用户进程入口点：从 thisproc()->ucontext 恢复并跳转到用户态
.global trap_return
trap_return:
    // 获取 ucontext 指针
    bl get_user_context_ptr
    mov x9, x0              // x9 = ucontext 指针
    
    // 恢复spsr_el1
    ldr x10, [x9, #(33 * 8)]
    msr spsr_el1, x10
    
    // 恢复elr_el1
    ldr x10, [x9, #(32 * 8)]
    msr elr_el1, x10
    
    // 恢复sp_el0
    ldr x10, [x9, #(31 * 8)]
    msr sp_el0, x10
    
    // 保存 x9 的目标值
    ldr x10, [x9, #(9 * 8)]
    
    // 恢复x0-x30（最后恢复x9）
    ldp x0, x1, [x9, #(0 * 8)]
    ldp x2, x3, [x9, #(2 * 8)]
    ldp x4, x5, [x9, #(4 * 8)]
    ldp x6, x7, [x9, #(6 * 8)]
    ldr x8, [x9, #(8 * 8)]
    // x9 稍后恢复
    ldp x11, x12, [x9, #(10 * 8)]
    ldp x13, x14, [x9, #(12 * 8)]
    ldp x15, x16, [x9, #(14 * 8)]
    ldp x17, x18, [x9, #(16 * 8)]
    ldp x19, x20, [x9, #(18 * 8)]
    ldp x21, x22, [x9, #(20 * 8)]
    ldp x23, x24, [x9, #(22 * 8)]
    ldp x25, x26, [x9, #(24 * 8)]
    ldp x27, x28, [x9, #(26 * 8)]
    ldp x29, x30, [x9, #(28 * 8)]
    
    // 最后恢复x9
    mov x9, x10
    
    eret
