#include <aarch64/mmu.h>
#include <common/rc.h>
#include <common/spinlock.h>
#include <common/string.h>
#include <driver/memlayout.h>
#include <kernel/mem.h>
// #include <kernel/printk.h>

RefCount kalloc_page_cnt;

// ========== 页级分配器 ==========
typedef struct FreePageNode {
    struct FreePageNode* next;
} FreePageNode;

static FreePageNode* free_page_list = NULL;
static SpinLock page_lock;

// ========== 细粒度分配器 ==========
// 每个内存块的header，记录大小信息
typedef struct BlockHeader {
    u64 size;  // 实际分配的块大小（包含header）
} BlockHeader;

// Slab分配器：为不同大小类别维护空闲链表
#define NUM_SIZE_CLASSES 9
static FreePageNode* slab_free_lists[NUM_SIZE_CLASSES];
static SpinLock slab_locks[NUM_SIZE_CLASSES];

// 大小类别定义（用户可用空间，不包含header的8字节）
// 16, 32, 64, 128, 256, 512, 1024, 2048
static const u64 size_classes[] = {16, 32, 64, 128, 256, 512, 1024, 2048, 4096};

// 根据请求大小获取对应的size class索引
static inline int get_size_class_index(u64 size) {
    // size已经考虑了对齐，这里找到>=size的最小size class
    for (int i = 0; i < NUM_SIZE_CLASSES; i++) {
        if (size <= size_classes[i])
            return i;
    }
    return -1;
}

// 根据请求大小计算满足对齐要求的实际大小
static inline u64 align_size(u64 size) {
    if (size <= 1)
        return 1;
    else if (size <= 2)
        return 2;
    else if (size <= 4)
        return 4;
    else if (size <= 8)
        return 8;
    else
        return round_up(size, 8);  // >=16只需8字节对齐
}

void kinit() {
    init_rc(&kalloc_page_cnt);
    
    // 初始化页级分配器
    init_spinlock(&page_lock);
    free_page_list = NULL;
    
    // 初始化slab分配器
    for (int i = 0; i < NUM_SIZE_CLASSES; i++) {
        init_spinlock(&slab_locks[i]);
        slab_free_lists[i] = NULL;
    }
    
    // 构建空闲页链表
    extern char end[];
    u64 start_pa = K2P((u64)end);
    start_pa = round_up(start_pa, PAGE_SIZE);
    
    for (u64 pa = start_pa; pa + PAGE_SIZE <= PHYSTOP; pa += PAGE_SIZE) {
        FreePageNode* node = (FreePageNode*)P2K(pa);
        node->next = free_page_list;
        free_page_list = node;
    }
}

void* kalloc_page() {
    increment_rc(&kalloc_page_cnt);
    
    acquire_spinlock(&page_lock);
    
    if (free_page_list == NULL) {
        release_spinlock(&page_lock);
        return NULL;
    }
    
    FreePageNode* page = free_page_list;
    free_page_list = page->next;
    
    release_spinlock(&page_lock);
    
    // 清零页面
    memset(page, 0, PAGE_SIZE);
    
    return (void*)page;
}

void kfree_page(void* p) {
    decrement_rc(&kalloc_page_cnt);
    
    if (p == NULL)
        return;
    
    // 检查地址合法性
    u64 pa = K2P((u64)p);
    if (pa < EXTMEM || pa >= PHYSTOP)
        return;
    
    FreePageNode* node = (FreePageNode*)p;
    
    acquire_spinlock(&page_lock);
    node->next = free_page_list;
    free_page_list = node;
    release_spinlock(&page_lock);
}

void* kalloc(unsigned long long size) {
    if (size == 0 || size > PAGE_SIZE / 2)
        return NULL;
    
    // 计算对齐后的大小
    u64 aligned_size = align_size(size);
    
    // 找到合适的size class
    int class_idx = get_size_class_index(aligned_size);
    if (class_idx < 0)
        return NULL;
    
    u64 block_size = size_classes[class_idx];
    u64 total_size = block_size + sizeof(BlockHeader);
    
    acquire_spinlock(&slab_locks[class_idx]);
    
    // 如果空闲链表为空，分配新页并切分
    if (slab_free_lists[class_idx] == NULL) {
        release_spinlock(&slab_locks[class_idx]);
        
        void* new_page = kalloc_page();
        if (new_page == NULL)
            return NULL;
        
        acquire_spinlock(&slab_locks[class_idx]);
        
        // 将页面切分成多个block
        u64 num_blocks = PAGE_SIZE / total_size;
        for (u64 i = 0; i < num_blocks; i++) {
            u8* block_ptr = (u8*)new_page + i * total_size;
            FreePageNode* node = (FreePageNode*)block_ptr;
            node->next = slab_free_lists[class_idx];
            slab_free_lists[class_idx] = node;
        }
    }
    
    // 从空闲链表取出一个block
    FreePageNode* block = slab_free_lists[class_idx];
    slab_free_lists[class_idx] = block->next;
    
    release_spinlock(&slab_locks[class_idx]);
    
    // 设置header
    BlockHeader* header = (BlockHeader*)block;
    header->size = block_size;
    
    // 返回用户可用的地址（header之后）
    void* user_ptr = (void*)((u8*)block + sizeof(BlockHeader));
    
    return user_ptr;
}

void kfree(void* ptr) {
    if (ptr == NULL)
        return;
    
    // 获取header
    BlockHeader* header = (BlockHeader*)((u8*)ptr - sizeof(BlockHeader));
    u64 block_size = header->size;
    
    // 找到对应的size class
    int class_idx = get_size_class_index(block_size);
    if (class_idx < 0)
        return;
    
    // 将block放回空闲链表
    FreePageNode* node = (FreePageNode*)header;
    
    acquire_spinlock(&slab_locks[class_idx]);
    node->next = slab_free_lists[class_idx];
    slab_free_lists[class_idx] = node;
    release_spinlock(&slab_locks[class_idx]);
}
