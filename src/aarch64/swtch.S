// Do kernel-mode context switch
// x0 (first parameter): new context ptr
// x1 (second parameter): addr to save old context ptr

//栈是从下往上生长的！
#define pushp(a, b) stp a, b, [sp, #-0x10]!
#define popp(a, b) ldp a, b, [sp], #0x10 


.globl swtch
swtch:
// TODO: save and restore KernelContext
pushp(x28, x29)
pushp(x26, x27)
pushp(x24, x25)
pushp(x22, x23)
pushp(x20, x21)
pushp(x1, x19)  // x19-x29: callee-saved

pushp(lr, x0)
mov x2, xp
str x2, [x1]        // save old context ptr
mov sp, x0        // switch to new context
popp(lr, x0)    
popp(x1, x19)
popp(x20, x21)
popp(x22, x23)
popp(x24, x25)
popp(x26, x27)
popp(x28, x29)
ret
