// Switch 2: os_unfair_lock is a libnx mutex (u32, 0 = unlocked).
#pragma once
#include <switch/types.h>
#include <switch/kernel/mutex.h>

typedef Mutex os_unfair_lock;
#define OS_UNFAIR_LOCK_INIT 0
static inline void os_unfair_lock_lock(os_unfair_lock *lock) { mutexLock(lock); }
static inline void os_unfair_lock_unlock(os_unfair_lock *lock) { mutexUnlock(lock); }
