// Host heap split decided at startup by switch2/hostmem.c (diagnostics).
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool override;              // the loader passed its heap (heap override)
    uint64_t override_address;  // where, and its size as passed
    uint64_t override_size;
    uint64_t size;              // host heap kept for malloc
    // Why the override was or was not shrunk:
    uint32_t query_rc, block_type, base_rc, set_rc;   // set_rc 0 also when not tried
    uint32_t restore_rc;        // heap regrown at exit (hostmem_exit)
    uint64_t block_address, block_size, heap_base;
    uint64_t heap_window;       // portal2_donk: guest window at the top of the heap (0: not used)
} HostmemHeap;
extern HostmemHeap hostmem_heap;
// Releases the guest window and restores the loader's heap size; call it
// from userAppExit, before the loader resumes.
void hostmem_exit(void);
