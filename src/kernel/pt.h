#pragma once

#include <aarch64/mmu.h>

// 页表目录结构
struct pgdir {
    PTEntriesPtr pt;  // 页表条目指针
};

// 初始化页表目录
void init_pgdir(struct pgdir *pgdir);
WARN_RESULT PTEntriesPtr get_pte(struct pgdir *pgdir, u64 va, bool alloc);
void free_pgdir(struct pgdir *pgdir);
// 附加页表目录（激活页表）
void attach_pgdir(struct pgdir *pgdir);
