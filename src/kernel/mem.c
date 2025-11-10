#include <aarch64/mmu.h>
#include <common/rc.h>
#include <common/spinlock.h>
#include <driver/memlayout.h>
#include <kernel/mem.h>
#include <kernel/printk.h>

#define NUM_SIZE_CLASSES 8

RefCount kalloc_page_cnt;

typedef struct Run {
    struct Run *next;
} Run;

static SpinLock kalloc_lock;
static Run *free_list;

// 内存分配器：支持不同大小的内存块分配
// 使用多个固定大小的内存池（slab allocator）

// 支持的块大小：16, 32, 64, 128, 256, 512, 1024, 2048 
static const u64 size_classes[NUM_SIZE_CLASSES] = {
    16, 32, 64, 128, 256, 512, 1024, 2048
};  // 大于2048字节的请求直接使用kalloc_page分配整页，否则使用slab allocator分配

typedef struct Block {
    struct Block *next;
} Block;

typedef struct {
    SpinLock lock;
    Block *free_list;
    u64 block_size;
} SizeClass;

static SizeClass slab_allocators[NUM_SIZE_CLASSES];

extern char end[];

static void freerange(u64 pa_start, u64 pa_end)
{
    u64 p = round_up(pa_start, PAGE_SIZE);
    for (; p + PAGE_SIZE <= pa_end; p += PAGE_SIZE) {
        Run *r = (Run *)P2K(p);
        r->next = free_list;
        free_list = r;
    }
}

void kinit() {
    init_rc(&kalloc_page_cnt);

    init_spinlock(&kalloc_lock);

    u64 pa_start = K2P(end);
    if (pa_start < EXTMEM)
        pa_start = EXTMEM;
    freerange(pa_start, PHYSTOP);

    // 初始化所有size class的分配器
    for (int i = 0; i < NUM_SIZE_CLASSES; i++) {
        init_spinlock(&slab_allocators[i].lock);
        slab_allocators[i].free_list = NULL;
        slab_allocators[i].block_size = size_classes[i];
    }
}

void* kalloc_page() {
    acquire_spinlock(&kalloc_lock);
    Run *r = free_list;
    if (r)
        free_list = r->next;
    release_spinlock(&kalloc_lock);

    if (!r)
        return NULL;

    increment_rc(&kalloc_page_cnt);
    return (void *)r;
}

void kfree_page(void* p) {
    if (!p)
        return;

    ASSERT((((u64)p) & (PAGE_SIZE - 1)) == 0);
    u64 pa = K2P(p);
    ASSERT(pa >= EXTMEM && pa + PAGE_SIZE <= PHYSTOP);

    Run *r = (Run *)p;
    acquire_spinlock(&kalloc_lock);
    r->next = free_list;
    free_list = r;
    release_spinlock(&kalloc_lock);

    decrement_rc(&kalloc_page_cnt);
}

// 选择合适的size class索引
static int get_size_class_index(u64 size) {
    // 需要额外8字节存储元数据（size class索引）
    u64 total_size = size + sizeof(u64);
    
    for (int i = 0; i < NUM_SIZE_CLASSES; i++) {
        if (total_size <= size_classes[i]) {
            return i;
        }
    }
    return -1; // 超过最大支持的大小
}

// 从指定的size class分配一个新页并分割成块
static void refill_size_class(int class_idx) {
    SizeClass *sc = &slab_allocators[class_idx];
    u64 block_size = sc->block_size;
    
    // 分配一个新页
    void *page = kalloc_page();
    if (!page)
        return;
    
    // 将页分割成多个块，每个块的开头8字节存储size class索引
    u64 num_blocks = PAGE_SIZE / block_size;
    for (u64 i = 0; i < num_blocks; i++) {
        Block *block = (Block *)((u8 *)page + i * block_size);
        // 在块的开头存储size class索引
        *(u64 *)block = class_idx;
        // 将块加入空闲链表（跳过元数据部分）
        Block *data_block = (Block *)((u8 *)block + sizeof(u64));
        data_block->next = sc->free_list;
        sc->free_list = data_block;
    }
}

void* kalloc(unsigned long long size) {
    if (size == 0 || size > PAGE_SIZE)
        return NULL;
    
    // 对于整页分配，直接使用kalloc_page
    if (size > PAGE_SIZE / 2) {
        return kalloc_page();
    }
    
    int class_idx = get_size_class_index(size);
    if (class_idx < 0)
        return NULL;
    
    SizeClass *sc = &slab_allocators[class_idx];
    
    acquire_spinlock(&sc->lock);
    
    // 如果空闲链表为空，填充新的块
    if (sc->free_list == NULL) {
        refill_size_class(class_idx);
    }
    
    // 从空闲链表中取出一个块
    Block *block = sc->free_list;
    if (block) {
        sc->free_list = block->next;
    }
    
    release_spinlock(&sc->lock);
    
    return (void *)block;
}

void kfree(void* ptr) {
    if (!ptr)
        return;
    
    // 检查是否是页对齐的（整页分配）
    if (((u64)ptr & (PAGE_SIZE - 1)) == 0) {
        kfree_page(ptr);
        return;
    }
    
    // 从块的前面8字节读取size class索引
    u64 *metadata = (u64 *)((u8 *)ptr - sizeof(u64));
    int class_idx = *metadata;
    
    // 验证索引有效性
    if (class_idx < 0 || class_idx >= NUM_SIZE_CLASSES)
        return;
    
    SizeClass *sc = &slab_allocators[class_idx];
    
    // 将块归还到空闲链表
    Block *block = (Block *)ptr;
    
    acquire_spinlock(&sc->lock);
    block->next = sc->free_list;
    sc->free_list = block;
    release_spinlock(&sc->lock);
}
