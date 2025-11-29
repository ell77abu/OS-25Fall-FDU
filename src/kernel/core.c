#include <aarch64/intrinsic.h>
#include <kernel/cpu.h>
#include <kernel/printk.h>
#include <kernel/sched.h>
#include <test/test.h>
#include <driver/virtio.h>
#include <common/buf.h>

u32 fs_start_lba;
u32 fs_num_blocks;

volatile bool panic_flag;

NO_RETURN void idle_entry()
{
    set_cpu_on();
    while (1) {
        // 启动调度定时器，然后yield让出CPU
        // 如果有进程在队列中，会被调度执行；否则继续idle
        start_sched_tick_on_this_cpu();
        yield();
        if (panic_flag)
            break;
        arch_with_trap
        {
            arch_wfi();
        }
    }
    set_cpu_off();
    arch_stop_cpu();
}

NO_RETURN void kernel_entry()
{
    printk("Hello world! (Core %lld)\n", cpuid());
    // proc_test();
    // vm_test();
    // user_proc_test();
    io_test();

    /* LAB 4 TODO 3 BEGIN */
    Buf b;
    b.block_no = 0;
    b.flags = 0;
    virtio_blk_rw(&b);
    
    // Partition 2 entry is at offset 0x1CE (462)
    // LBA start at offset 0x8 (462 + 8 = 470)
    // Number of sectors at offset 0xC (462 + 12 = 474)
    u8 *entry = b.data + 0x1CE;
    fs_start_lba = *(u32 *)(entry + 8);
    fs_num_blocks = *(u32 *)(entry + 0xC);
    
    printk("Partition 2: LBA start %d, size %d blocks\n", fs_start_lba, fs_num_blocks);
    /* LAB 4 TODO 3 END */

    // 测试完成后直接退出，避免占用CPU时间
    exit(0);
}

NO_INLINE NO_RETURN void _panic(const char *file, int line)
{
    printk("=====%s:%d PANIC%lld!=====\n", file, line, cpuid());
    panic_flag = true;
    set_cpu_off();
    for (int i = 0; i < NCPU; i++) {
        if (cpus[i].online)
            i--;
    }
    printk("Kernel PANIC invoked at %s:%d. Stopped.\n", file, line);
    arch_stop_cpu();
}