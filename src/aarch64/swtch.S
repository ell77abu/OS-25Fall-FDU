// Do kernel-mode context switch
// x0 (first parameter): new context ptr
// x1 (second parameter): addr to save old context ptr

#define pushp(a, b) stp a, b, [sp, #-0x10]!
#define popp(a, b) ldp a, b, [sp], #0x10 

.globl swtch
swtch:
    // 保存当前上下文到 old context
    // 注意：ARM64 栈是向下增长的
    
    // 保存 callee-saved 寄存器 x19-x28 (5对，共10个寄存器)
    pushp(x19, x20)
    pushp(x21, x22)
    pushp(x23, x24)
    pushp(x25, x26)
    pushp(x27, x28)
    
    // 保存帧指针和链接寄存器
    pushp(x29, x30)
    
    // 保存栈指针到 old context
    mov x10, sp
    str x10, [x1]      // *old_ctx = sp
    
    // 恢复 new context
    mov sp, x0         // sp = new_ctx
    
    // 恢复帧指针和链接寄存器
    popp(x29, x30)
    
    // 恢复 callee-saved 寄存器 x19-x28
    popp(x27, x28)
    popp(x25, x26)
    popp(x23, x24)
    popp(x21, x22)
    popp(x19, x20)
    
    ret

// 进程入口包装函数
// 从 x19 和 x20 读取参数，调用 proc_entry(x19, x20)
.globl proc_entry_wrapper
proc_entry_wrapper:
    mov x0, x19        // 第一个参数: entry
    mov x1, x20        // 第二个参数: arg
    b proc_entry       // 跳转到 proc_entry
