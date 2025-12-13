// Do kernel-mode context switch
// x0 (first parameter): new context ptr
// x1 (second parameter): addr to save old context ptr

#define pushp(a, b) stp a, b, [sp, #-0x10]!
#define popp(a, b) ldp a, b, [sp], #0x10 

.globl swtch
swtch:
    // save and restore KernelContext

    // Reserve space for x0, x1
    pushp(x0, x1)
    // 保存被调用者保存寄存器 x19-x30 (lr)
    pushp(x29, lr)  // x29: 帧指针, lr: 链接寄存器
    pushp(x27, x28)
    pushp(x25, x26)
    pushp(x23, x24)
    pushp(x21, x22)
    pushp(x19, x20)

    mov x2, sp
    str x2, [x1]
    // 切换到新进程的栈指针（恢复新上下文）
    mov sp, x0

    // 恢复被调用者保存寄存器（按相反顺序）
    popp(x19, x20)
    popp(x21, x22)
    popp(x23, x24)
    popp(x25, x26)
    popp(x27, x28)
    popp(x29, lr)
    popp(x0, x1)
    ret
