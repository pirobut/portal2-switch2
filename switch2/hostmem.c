// Guest window on Horizon. runtime/rt.c reserves 4 GiB + a guard with
// mmap(PROT_NONE); here that reservation is a free range of the process's
// alias region, and svcMapPhysicalMemory backs only the pages the guest makes
// accessible (zeroed, as fresh anonymous pages are). PROT_NONE over backed
// pages keeps their contents (svcSetMemoryPermission); MAP_FIXED anonymous
// mappings and munmap give the memory back (svcUnmapPhysicalMemory).
#include <sys/mman.h>
#include <switch.h>
#include "hostmem.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define PAGE 0x1000u
static uintptr_t window, window_size;
static Mutex lock;

// HOSTMEM_HEAP_WINDOW (portal2_donk.nro, any host title): a host process without system
// resource (Donkey Kong Bananza) gets 0xfa01 (InvalidState) from svcMapPhysicalMemory.
// The guest window is then the top 4 GiB of the loader's heap instead: always backed and
// read/write (no permission changes: no kernel block churn), freed pages are zeroed. The
// guard (rt.c: 64 KiB past the window) is carved from the heap too, made inaccessible, so
// nothing depends on what the host title maps after its heap. A heap too small for that
// (under 4 GiB + 2 MiB + MIN_HOST_HEAP) falls back to physical memory (hosts with system
// resource, e.g. Mario Kart World).
#define GUEST_WINDOW (UINT64_C(1) << 32)
#define GUARD_ROOM   UINT64_C(0x200000)   // room for rt.c's guard between the window and the heap's end
static uintptr_t heap_window;   // 0: physical memory mode
static uintptr_t guard_size;    // guard pages set to Perm_None (heap mode), restored at exit

// libnx gives the host heap (mimalloc: Mesa, SDL, the runtime's malloc) all
// free memory, the loader's heap override included, which would leave the
// guest window nothing to back. This replaces libounce's weak
// __libnx_initheap: the host heap keeps all but GUEST_RESERVE bytes (never
// less than MIN_HOST_HEAP). shortcut: fixed split; tune from used_memory
// once the whole game runs.
#define GUEST_RESERVE (UINT64_C(3584) << 20)
#define MIN_HOST_HEAP (UINT64_C(1) << 30)
#define HEAP_ALIGN    UINT64_C(0x200000)
extern char *fake_heap_start, *fake_heap_end;
HostmemHeap hostmem_heap;
static u64 original_heap_size;   // process heap before the shrink (0: untouched)

static u64 host_share(u64 available) {
    u64 host = available > GUEST_RESERVE + MIN_HOST_HEAP ? available - GUEST_RESERVE : MIN_HOST_HEAP;
    return host & ~(HEAP_ALIGN - 1);
}

void __libnx_initheap(void) {
    u64 total = 0, used = 0;
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    void *address = NULL;
    u64 size = 0;
    hostmem_heap.override = envHasHeapOverride();
    if (hostmem_heap.override) {
        address = envGetHeapOverrideAddr();
        size = envGetHeapOverrideSize();
        hostmem_heap.override_size = size;
        // Shrink from the top, only when the override is the end of the process
        // heap (the loader keeps its own part below it).
        u64 host = host_share(size + (total > used ? total - used : 0));
        uintptr_t end = (uintptr_t)address + size;
        MemoryInfo info = {0};
        u32 page_info;
        u64 heap_base = 0;
        hostmem_heap.override_address = (uintptr_t)address;
        hostmem_heap.query_rc = svcQueryMemory(&info, &page_info, end - 1);
        hostmem_heap.block_type = info.type, hostmem_heap.block_address = info.addr, hostmem_heap.block_size = info.size;
        hostmem_heap.base_rc = svcGetInfo(&heap_base, InfoType_HeapRegionAddress, CUR_PROCESS_HANDLE, 0);
        hostmem_heap.heap_base = heap_base;
#ifdef HOSTMEM_HEAP_WINDOW
        if (R_SUCCEEDED(hostmem_heap.query_rc) && info.type == MemType_Heap
            && size >= GUEST_WINDOW + GUARD_ROOM + MIN_HOST_HEAP) {
            heap_window = (end - GUEST_WINDOW - GUARD_ROOM) & ~(HEAP_ALIGN - 1);
            hostmem_heap.heap_window = heap_window;
            size = heap_window - (uintptr_t)address;
        } else
#endif
        if (host < size && R_SUCCEEDED(hostmem_heap.query_rc) && info.type == MemType_Heap && info.addr + info.size == end
            && R_SUCCEEDED(hostmem_heap.base_rc) && heap_base <= (uintptr_t)address) {
            // svcSetHeapSize takes multiples of 2 MiB: round the kept heap up.
            u64 heap_size = ((uintptr_t)address - heap_base + host + HEAP_ALIGN - 1) & ~(HEAP_ALIGN - 1);
            void *base = NULL;
            hostmem_heap.set_rc = svcSetHeapSize(&base, heap_size);
            if (R_SUCCEEDED(hostmem_heap.set_rc) && (uintptr_t)base == heap_base) {
                size = heap_base + heap_size - (uintptr_t)address;
                original_heap_size = end - heap_base;
            }
        }
    } else {
        size = host_share(total > used ? total - used : 0);
        if (R_FAILED(svcSetHeapSize(&address, size))) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_HeapAllocFailed));
    }
    hostmem_heap.size = size;
    fake_heap_start = address;
    fake_heap_end = (char *)address + size;
}

static uintptr_t page_up(uintptr_t value) { return (value + PAGE - 1) & ~(uintptr_t)(PAGE - 1); }

static int inside(uintptr_t address, size_t length) {
    return window && !(address & (PAGE - 1)) && address >= window && length <= window_size
        && address - window <= window_size - length;
}

static u32 permission(int protection) {
    if (protection & PROT_WRITE) return Perm_Rw;
    return protection & (PROT_READ | PROT_EXEC) ? Perm_R : Perm_None;
}

// One block of [address, end) as the kernel sees it: its end and whether it is backed.
static int query(uintptr_t address, uintptr_t end, uintptr_t *stop, int *backed, u32 *perm) {
    MemoryInfo info;
    u32 page_info;
    if (R_FAILED(svcQueryMemory(&info, &page_info, address))) return -1;
    *stop = info.addr + info.size < end ? info.addr + info.size : end;
    *backed = info.type != MemType_Unmapped;
    *perm = info.perm;
    return 0;
}

// Backs the unbacked parts of [address, end) with zeroed pages; all of it ends read/write.
static int commit(uintptr_t address, uintptr_t end) {
    if (heap_window) return end <= heap_window + GUEST_WINDOW ? 0 : -1;
    while (address < end) {
        uintptr_t stop; int backed; u32 perm;
        if (query(address, end, &stop, &backed, &perm)) return -1;
        if (!backed) {
            Result rc = svcMapPhysicalMemory((void *)address, stop - address);
            if (R_FAILED(rc)) {
                static int reported;   // the first failures only: why the guest got no memory
                if (reported++ < 4) fprintf(stderr, "[hostmem] svcMapPhysicalMemory(%#lx, %#lx) = %#x\n", address, stop - address, rc);
                return -1;
            }
            memset((void *)address, 0, stop - address);
        } else if (perm != Perm_Rw && R_FAILED(svcSetMemoryPermission((void *)address, stop - address, Perm_Rw))) {
            return -1;
        }
        address = stop;
    }
    return 0;
}

// Gives back the backed parts of [address, end).
static int decommit(uintptr_t address, uintptr_t end) {
    if (heap_window) {
        uintptr_t top = heap_window + GUEST_WINDOW;
        if (address < top) memset((void *)address, 0, (end < top ? end : top) - address);
        return 0;
    }
    while (address < end) {
        uintptr_t stop; int backed; u32 perm;
        if (query(address, end, &stop, &backed, &perm)) return -1;
        if (backed) {
            if (perm != Perm_Rw && R_FAILED(svcSetMemoryPermission((void *)address, stop - address, Perm_Rw))) return -1;
            if (R_FAILED(svcUnmapPhysicalMemory((void *)address, stop - address))) return -1;
        }
        address = stop;
    }
    return 0;
}

// Sets perm on the backed parts of [address, end); unbacked parts stay inaccessible.
static int protect(uintptr_t address, uintptr_t end, u32 perm) {
    if (heap_window) return 0;
    while (address < end) {
        uintptr_t stop; int backed; u32 current;
        if (query(address, end, &stop, &backed, &current)) return -1;
        if (backed && current != perm && R_FAILED(svcSetMemoryPermission((void *)address, stop - address, perm)))
            return -1;
        address = stop;
    }
    return 0;
}

// First 2 MiB-aligned free range of the alias region that holds length bytes.
static int reserve(size_t length) {
    u64 base, size;
    if (R_FAILED(svcGetInfo(&base, InfoType_AliasRegionAddress, CUR_PROCESS_HANDLE, 0))
        || R_FAILED(svcGetInfo(&size, InfoType_AliasRegionSize, CUR_PROCESS_HANDLE, 0)))
        return -1;
    uintptr_t need = page_up(length), address = base, end = base + size;
    if (heap_window) {   // the guard: heap pages past the window, made inaccessible
        uintptr_t top = heap_window + GUEST_WINDOW;
        Result rc = need < GUEST_WINDOW || need > GUEST_WINDOW + GUARD_ROOM ? MAKERESULT(Module_Libnx, LibnxError_BadInput)
                  : need == GUEST_WINDOW ? 0 : svcSetMemoryPermission((void *)top, need - GUEST_WINDOW, Perm_None);
        if (R_FAILED(rc)) { fprintf(stderr, "[hostmem] garde %#lx+%#lx dans le tas : rc %#x\n", top, need - GUEST_WINDOW, rc); return -1; }
        guard_size = need - GUEST_WINDOW;
        memset((void *)heap_window, 0, GUEST_WINDOW);   // the loader's heap is not zeroed
        window = heap_window, window_size = need;
        return 0;
    }
    while (address < end) {
        MemoryInfo info;
        u32 page_info;
        if (R_FAILED(svcQueryMemory(&info, &page_info, address))) return -1;
        uintptr_t block_end = info.addr + info.size < end ? info.addr + info.size : end;
        uintptr_t start = (address + 0x1fffff) & ~(uintptr_t)0x1fffff;
        if (info.type == MemType_Unmapped && start < block_end && block_end - start >= need) {
            window = start, window_size = need;
            return 0;
        }
        address = block_end;
    }
    return -1;
}

// File contents for a MAP_FIXED file mapping, without moving the file offset.
// shortcut: MAP_SHARED writes are not written back to the file; the game only
// maps files to read them.
static int load(int fd, off_t offset, uintptr_t address, size_t length) {
    off_t saved = lseek(fd, 0, SEEK_CUR);
    if (saved < 0 || lseek(fd, offset, SEEK_SET) < 0) return -1;
    size_t done = 0;
    while (done < length) {
        ssize_t n = read(fd, (void *)(address + done), length - done);
        if (n < 0) { lseek(fd, saved, SEEK_SET); return -1; }
        if (n == 0) break;   // past the end of the file: the rest stays zero
        done += (size_t)n;
    }
    return lseek(fd, saved, SEEK_SET) < 0 ? -1 : 0;
}

void *mmap(void *address, size_t length, int protection, int flags, int fd, off_t offset) {
    uintptr_t a = (uintptr_t)address, end = a + page_up(length);
    void *result = MAP_FAILED;
    mutexLock(&lock);
    if (!length) errno = EINVAL;
    else if (!(flags & MAP_FIXED)) {
        if (window || address || protection != PROT_NONE || !(flags & MAP_ANON)) errno = ENOTSUP;
        else if (reserve(length)) errno = ENOMEM;
        else result = (void *)window;
    } else if (!inside(a, length)) errno = EINVAL;
    else if (decommit(a, end)) errno = ENOMEM;
    else if ((flags & MAP_ANON) && protection == PROT_NONE) result = address;
    else if (commit(a, end)) errno = ENOMEM;
    else if (!(flags & MAP_ANON) && load(fd, offset, a, length)) errno = EIO;
    else if (protect(a, end, permission(protection))) errno = EACCES;
    else result = address;
    mutexUnlock(&lock);
    return result;
}

int munmap(void *address, size_t length) {
    uintptr_t a = (uintptr_t)address;
    int result = -1;
    mutexLock(&lock);
    if (!length || !inside(a, length)) errno = EINVAL;
    else if (decommit(a, a + page_up(length))) errno = ENOMEM;
    else {
        if (a == window && page_up(length) == window_size) window = window_size = 0;
        result = 0;
    }
    mutexUnlock(&lock);
    return result;
}

int mprotect(void *address, size_t length, int protection) {
    uintptr_t a = (uintptr_t)address, end = a + page_up(length);
    int result = -1;
    mutexLock(&lock);
    if (!inside(a, length)) errno = EINVAL;
    else if (protection == PROT_NONE ? protect(a, end, Perm_None) : commit(a, end) || protect(a, end, permission(protection)))
        errno = ENOMEM;
    else result = 0;
    mutexUnlock(&lock);
    return result;
}

int madvise(void *address, size_t length, int advice) {
    (void)advice;   // advisory only; MADV_DONTNEED zeroing is done by runtime/vm.c itself
    if (!inside((uintptr_t)address, length)) { errno = EINVAL; return -1; }
    return 0;
}

// The loader resumes with the heap it passed: give the guest pages back, then
// grow the heap to its former size. Call from userAppExit (libnx exit hook).
void hostmem_exit(void) {
    mutexLock(&lock);
    if (heap_window) {   // the loader takes its heap back as it is, guard readable again
        if (guard_size && R_SUCCEEDED(svcSetMemoryPermission((void *)(heap_window + GUEST_WINDOW), guard_size, Perm_Rw)))
            guard_size = 0;
        window = window_size = 0;
    }
    else if (window && !decommit(window, window + window_size)) window = window_size = 0;
    mutexUnlock(&lock);
    if (original_heap_size) {
        void *base = NULL;
        hostmem_heap.restore_rc = svcSetHeapSize(&base, original_heap_size);
        if (R_SUCCEEDED(hostmem_heap.restore_rc)) original_heap_size = 0;
    }
}
