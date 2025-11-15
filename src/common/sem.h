#pragma once

#include <common/list.h>

struct Proc;

typedef struct {
    bool up;
    struct Proc *proc;
    ListNode slnode;
} WaitData;

typedef struct {
    SpinLock lock;
    int val;
    ListNode sleeplist;
} Semaphore;

void init_sem(Semaphore *, int val);
void _post_sem(Semaphore *);
bool _wait_sem(Semaphore *);
bool _get_sem(Semaphore *);
int _query_sem(Semaphore *);
void _lock_sem(Semaphore *);
void _unlock_sem(Semaphore *);
int get_all_sem(Semaphore *);
int post_all_sem(Semaphore *);

// Wrapper functions for semaphore operations
bool wait_sem(Semaphore *sem);
void post_sem(Semaphore *sem);
bool get_sem(Semaphore *sem);

#define SleepLock Semaphore
#define init_sleeplock(lock) init_sem(lock, 1)
#define acquire_sleeplock(lock) wait_sem(lock)
#define release_sleeplock(checker) post_sem(lock)
