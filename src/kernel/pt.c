#include <kernel/pt.h>
#include <kernel/mem.h>
#include <common/string.h>
#include <aarch64/intrinsic.h>

PTEntriesPtr get_pte(struct pgdir *pgdir, u64 va, bool alloc)
{
    // TODO:
    // Return a pointer to the PTE (Page Table Entry) for virtual address 'va'
    // If the entry not exists (NEEDN'T BE VALID), allocate it if alloc=true, or return NULL if false.
    // THIS ROUTINUE GETS THE PTE, NOT THE PAGE DESCRIBED BY PTE.
    // Return Kernel Address.
    
    // 如果顶层页表为空，需要分配
    if (pgdir->pt == NULL) {
        if (!alloc)
            return NULL;
        pgdir->pt = (PTEntriesPtr)kalloc_page();
        if (pgdir->pt == NULL)
            return NULL;
        memset(pgdir->pt, 0, PAGE_SIZE);
    }
    
    // 遍历4级页表
    PTEntriesPtr pt = pgdir->pt;
    
    // Level 0: VA_PART0
    u64 idx0 = VA_PART0(va);
    PTEntry *pte0 = &pt[idx0];
    if (!(*pte0 & PTE_VALID)) {
        if (!alloc)
            return NULL;
        PTEntriesPtr next_pt = (PTEntriesPtr)kalloc_page();
        if (next_pt == NULL)
            return NULL;
        memset(next_pt, 0, PAGE_SIZE);
        *pte0 = K2P(next_pt) | PTE_TABLE;
    }
    pt = (PTEntriesPtr)P2K(PTE_ADDRESS(*pte0));
    
    // Level 1: VA_PART1
    u64 idx1 = VA_PART1(va);
    PTEntry *pte1 = &pt[idx1];
    if (!(*pte1 & PTE_VALID)) {
        if (!alloc)
            return NULL;
        PTEntriesPtr next_pt = (PTEntriesPtr)kalloc_page();
        if (next_pt == NULL)
            return NULL;
        memset(next_pt, 0, PAGE_SIZE);
        *pte1 = K2P(next_pt) | PTE_TABLE;
    }
    pt = (PTEntriesPtr)P2K(PTE_ADDRESS(*pte1));
    
    // Level 2: VA_PART2
    u64 idx2 = VA_PART2(va);
    PTEntry *pte2 = &pt[idx2];
    if (!(*pte2 & PTE_VALID)) {
        if (!alloc)
            return NULL;
        PTEntriesPtr next_pt = (PTEntriesPtr)kalloc_page();
        if (next_pt == NULL)
            return NULL;
        memset(next_pt, 0, PAGE_SIZE);
        *pte2 = K2P(next_pt) | PTE_TABLE;
    }
    pt = (PTEntriesPtr)P2K(PTE_ADDRESS(*pte2));
    
    // Level 3: VA_PART3
    u64 idx3 = VA_PART3(va);
    return &pt[idx3];
}

void init_pgdir(struct pgdir *pgdir)
{
    pgdir->pt = NULL;
}

void free_pgdir(struct pgdir *pgdir)
{
    // TODO:
    // Free pages used by the page table. If pgdir->pt=NULL, do nothing.
    // DONT FREE PAGES DESCRIBED BY THE PAGE TABLE
    
    if (pgdir->pt == NULL)
        return;
    
    // 遍历 Level 0 页表
    PTEntriesPtr pt0 = pgdir->pt;
    for (int i0 = 0; i0 < N_PTE_PER_TABLE; i0++) {
        PTEntry pte0 = pt0[i0];
        if (!(pte0 & PTE_VALID))
            continue;
        
        // 获取 Level 1 页表
        PTEntriesPtr pt1 = (PTEntriesPtr)P2K(PTE_ADDRESS(pte0));
        for (int i1 = 0; i1 < N_PTE_PER_TABLE; i1++) {
            PTEntry pte1 = pt1[i1];
            if (!(pte1 & PTE_VALID))
                continue;
            
            // 获取 Level 2 页表
            PTEntriesPtr pt2 = (PTEntriesPtr)P2K(PTE_ADDRESS(pte1));
            for (int i2 = 0; i2 < N_PTE_PER_TABLE; i2++) {
                PTEntry pte2 = pt2[i2];
                if (!(pte2 & PTE_VALID))
                    continue;
                
                // 获取 Level 3 页表
                PTEntriesPtr pt3 = (PTEntriesPtr)P2K(PTE_ADDRESS(pte2));
                // Level 3 页表项指向实际的物理页，不需要释放
                // 只释放 Level 3 页表本身
                kfree_page(pt3);
            }
            // 释放 Level 2 页表
            kfree_page(pt2);
        }
        // 释放 Level 1 页表
        kfree_page(pt1);
    }
    // 释放 Level 0 页表
    kfree_page(pt0);
    pgdir->pt = NULL;
}

void attach_pgdir(struct pgdir *pgdir)
{
    extern PTEntries invalid_pt;
    if (pgdir->pt)
        arch_set_ttbr0(K2P(pgdir->pt));
    else
        arch_set_ttbr0(K2P(&invalid_pt));
}
