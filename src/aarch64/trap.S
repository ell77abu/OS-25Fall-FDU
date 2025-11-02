#define pushp(a, b) stp a, b, [sp, #-0x10]!
#define popp(a, b) ldp a, b, [sp], #0x10 

/* `exception_vector.S` send all traps here. */
.global trap_entry
trap_entry:
	// x0: UserContext*，由异常向量传入
	// 保存通用寄存器 x0-x30
	stp x0, x1, [x0, #0]
	stp x2, x3, [x0, #16]
	stp x4, x5, [x0, #32]
	stp x6, x7, [x0, #48]
	stp x8, x9, [x0, #64]
	stp x10, x11, [x0, #80]
	stp x12, x13, [x0, #96]
	stp x14, x15, [x0, #112]
	stp x16, x17, [x0, #128]
	stp x18, x19, [x0, #144]
	stp x20, x21, [x0, #160]
	stp x22, x23, [x0, #176]
	stp x24, x25, [x0, #192]
	stp x26, x27, [x0, #208]
	stp x28, x29, [x0, #224]
	str x30, [x0, #240]
	// 保存sp_el0, elr_el1, spsr_el1
	mrs x1, sp_el0
	str x1, [x0, #248]
	mrs x1, elr_el1
	str x1, [x0, #256]
	mrs x1, spsr_el1
	str x1, [x0, #264]

	// 调用trap_global_handler(UserContext*)
	mov x0, x0
	bl trap_global_handler

.global trap_return
trap_return:
	// x0: UserContext*
	ldp x1, x2, [x0, #0]
	ldp x3, x4, [x0, #16]
	ldp x5, x6, [x0, #32]
	ldp x7, x8, [x0, #48]
	ldp x9, x10, [x0, #64]
	ldp x11, x12, [x0, #80]
	ldp x13, x14, [x0, #96]
	ldp x15, x16, [x0, #112]
	ldp x17, x18, [x0, #128]
	ldp x19, x20, [x0, #144]
	ldp x21, x22, [x0, #160]
	ldp x23, x24, [x0, #176]
	ldp x25, x26, [x0, #192]
	ldp x27, x28, [x0, #208]
	ldp x29, x30, [x0, #224]
	// 恢复sp_el0, elr_el1, spsr_el1
	ldr x1, [x0, #248]
	msr sp_el0, x1
	ldr x1, [x0, #256]
	msr elr_el1, x1
	ldr x1, [x0, #264]
	msr spsr_el1, x1
	eret
