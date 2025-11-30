#pragma once

#include <aarch64/mmu.h>

// 页表目录结构
struct pgdir {
    PTEntriesPtr pt;  // 页表条目指针
};

// 初始化页表目录
void init_pgdir(struct pgdir *pgdir);
// 释放页表目录
void free_pgdir(struct pgdir *pgdir);
// 附加页表目录（激活页表）
void attach_pgdir(struct pgdir *pgdir);
