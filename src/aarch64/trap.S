#define pushp(a, b) stp a, b, [sp, #-0x10]!
#define popp(a, b) ldp a, b, [sp], #0x10 

/* `exception_vector.S` send all traps here. */

.global trap_entry
trap_entry:
    // save UserContext
    // 保存通用寄存器
    pushp(x28, x29)
    pushp(x26, x27)
    pushp(x24, x25)
    pushp(x22, x23)
    pushp(x20, x21)
    pushp(x18, x19)
    pushp(x16, x17)
    pushp(x14, x15)
    pushp(x12, x13)
    pushp(x10, x11)
    pushp(x8, x9)
    pushp(x6, x7)
    pushp(x4, x5)
    pushp(x2, x3)
    pushp(x0, x1)

    // 压入 lr 并预留 8 字节对齐空间
    pushp(lr, x0)

    // 使用通用寄存器传输系统寄存器
    mrs x1, spsr_el1  // 保存程序状态寄存器
    mrs x2, elr_el1   // 保存异常链接寄存器
    mrs x3, tpidr_el0 // 保存线程ID寄存器
    mrs x4, sp_el0    // 保存用户栈指针
    pushp(x1, x2)
    pushp(x3, x4)

    // 将用户上下文的地址作为参数传递给处理函数
    mov x0, sp

    bl trap_global_handler

    .global trap_return
    trap_return:
    // 恢复 UserContext
    // 恢复系统寄存器
    popp(x3, x4)
    popp(x1, x2)
    msr tpidr_el0, x3  // 恢复线程ID寄存器
    msr sp_el0, x4     // 恢复用户栈指针
    msr spsr_el1, x1   // 恢复程序状态寄存器
    msr elr_el1, x2    // 恢复异常链接寄存器

    // 弹出 lr 和预留的 8 字节
    popp(lr, x0)

    // 恢复通用寄存器（按相反顺序）
    popp(x0, x1)
    popp(x2, x3)
    popp(x4, x5)
    popp(x6, x7)
    popp(x8, x9)
    popp(x10, x11)
    popp(x12, x13)
    popp(x14, x15)
    popp(x16, x17)
    popp(x18, x19)
    popp(x20, x21)
    popp(x22, x23)
    popp(x24, x25)
    popp(x26, x27)
    popp(x28, x29)

    // 异常返回，返回到用户模式
    eret
