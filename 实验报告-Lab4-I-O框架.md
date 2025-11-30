# Lab 4 I/O 框架实验报告

## 1. 运行结果

（此处由学生自行粘贴运行结果）

---

## 2. 每个 TODO 对应的代码片段及实现思路分析

### TODO 1: 在 `virtio_blk_rw` 中通过 Semaphore 等待 I/O 请求完成

**代码位置**: `src/driver/virtio_blk.c:126-130`

```126:130:src/driver/virtio_blk.c
    /* LAB 4 TODO 1 BEGIN */
    release_spinlock(&disk.lk);
    while (!wait_sem(&b->sem));
    acquire_spinlock(&disk.lk);
    /* LAB 4 TODO 1 END */
```

**实现思路**:

1. **释放自旋锁**: 在发起 I/O 请求并通知设备后，需要释放 `disk.lk` 自旋锁。这是因为 `wait_sem` 会阻塞当前进程，如果持有自旋锁会导致死锁（其他进程无法获取锁，也无法唤醒当前进程）。

2. **等待信号量**: 使用 `while (!wait_sem(&b->sem))` 循环等待，直到信号量被唤醒。信号量在函数开始时初始化为 0（`init_sem(&b->sem, 0)`），因此会立即阻塞进程，让出 CPU 给其他进程执行。

3. **重新获取锁**: 等待完成后重新获取自旋锁，以便后续安全地访问共享数据结构（如 `disk.virtq.info[d0]`）并释放描述符。

**关键点**: 这里用 Semaphore 实现了条件变量的功能。进程在等待 I/O 完成时会进入睡眠状态，调度器可以调度其他进程执行，提高了系统并发度。

---

### TODO 2: 在中断处理函数中通知 `virtio_blk_rw` 请求已完成

**代码位置**: `src/driver/virtio_blk.c:155-160`

```155:160:src/driver/virtio_blk.c
        /* LAB 4 TODO 2 BEGIN */
        Buf *b = disk.virtq.info[d0].b;
        if (b) {
            post_sem(&b->sem);
        }
        /* LAB 4 TODO 2 END */
```

**实现思路**:

1. **获取缓冲区指针**: 从 `disk.virtq.info[d0].b` 中获取发起 I/O 请求时保存的 `Buf` 指针。这个指针在 `virtio_blk_rw` 中通过 `disk.virtq.info[d0].b = b` 设置。

2. **唤醒等待进程**: 调用 `post_sem(&b->sem)` 增加信号量值并唤醒等待的进程。如果信号量值小于等于 0，说明有进程在等待，`post_sem` 会从睡眠队列中取出一个进程并激活它。

3. **空指针检查**: 添加 `if (b)` 检查，确保指针有效后再操作，提高代码健壮性。

**关键点**: 中断处理函数在设备完成 I/O 操作后被调用，通过信号量机制通知等待的进程，实现了设备驱动与进程之间的同步。

---

### TODO 3: 在 `kernel_entry` 中解析 MBR 获得第二分区信息

**代码位置**: `src/kernel/core.c:41-55`

```41:55:src/kernel/core.c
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
```

**实现思路**:

1. **读取 MBR**: 创建 `Buf` 结构体，设置 `block_no = 0`（MBR 位于第 0 块），`flags = 0`（表示读操作），调用 `virtio_blk_rw(&b)` 读取 MBR 到 `b.data`。

2. **定位分区条目**: MBR 中第二分区条目位于偏移 `0x1CE`（十进制 462）。通过 `b.data + 0x1CE` 获取分区条目的起始地址。

3. **解析分区信息**: 根据 MBR 格式，分区条目中：
   - 偏移 `0x8`（相对于分区条目起始）存储分区的起始 LBA（4 字节）
   - 偏移 `0xC`（相对于分区条目起始）存储分区的扇区数（4 字节）

4. **保存全局变量**: 将解析得到的信息保存到全局变量 `fs_start_lba` 和 `fs_num_blocks` 中，供后续文件系统使用。

**关键点**: MBR 是磁盘的第一个扇区，包含分区表信息。通过解析 MBR 可以获取文件系统所在分区的起始位置和大小，这是后续实现文件系统的基础。

---

## 3. 实验总结与心得体会

### 实验总结

本实验实现了基于 VirtIO 的块设备驱动框架，主要包括三个核心部分：

1. **同步 I/O 机制**: 通过 Semaphore 实现了进程与设备驱动之间的同步。进程发起 I/O 请求后进入睡眠状态，设备完成操作后通过中断唤醒进程，实现了高效的异步 I/O 处理。

2. **中断处理**: 在中断处理函数中处理设备完成通知，通过信号量机制唤醒等待的进程，实现了设备驱动与进程之间的解耦。

3. **MBR 解析**: 在系统启动时读取并解析 MBR，获取文件系统分区的起始位置和大小，为后续文件系统的实现奠定了基础。

### 心得体会

1. **同步原语的重要性**: 通过 Semaphore 实现条件变量，让我深入理解了操作系统中的同步机制。在持有自旋锁时不能阻塞，需要先释放锁再等待，这是避免死锁的关键。

2. **中断驱动的 I/O**: 理解了中断驱动的 I/O 模型。设备异步完成操作后通过中断通知内核，内核再唤醒等待的进程，这种机制大大提高了系统的并发性能。

3. **VirtIO 架构**: 了解了 VirtIO 这种现代化的虚拟设备接口。通过共享内存（virtqueue）实现前后端通信，避免了频繁的寄存器访问，提高了 I/O 效率。

4. **MBR 格式**: 学习了 MBR 分区表的格式，理解了操作系统如何从磁盘的第一个扇区获取分区信息，这是文件系统实现的基础。

整个实验让我对操作系统的 I/O 子系统有了更深入的理解，特别是同步机制、中断处理和设备驱动的实现方式。

