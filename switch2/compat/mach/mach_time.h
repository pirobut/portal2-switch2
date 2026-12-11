// Switch 2: mach_absolute_time is the ARM system counter.
#pragma once
#include <stdint.h>
#include <switch/types.h>
#include <switch/arm/counter.h>

typedef struct { uint32_t numer, denom; } mach_timebase_info_data_t;

// ns = ticks * numer / denom, reduced so the product does not overflow.
static inline int mach_timebase_info(mach_timebase_info_data_t *info) {
    uint64_t numer = 1000000000, denom = armGetSystemTickFreq(), a = numer, b = denom;
    while (b) { uint64_t t = a % b; a = b; b = t; }
    info->numer = (uint32_t)(numer / a), info->denom = (uint32_t)(denom / a);
    return 0;
}
static inline uint64_t mach_absolute_time(void) { return armGetSystemTick(); }
