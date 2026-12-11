// Switch 2: the few sysctl names the runtime reads (switch2/compat.c):
// hw.memsize, hw.logicalcpu/hw.ncpu/hw.activecpu, hw[.perflevel0].l2cachesize.
// Shadows libounce's <sys/sysctl.h> (-Iswitch2/compat comes first), whose
// socket.o defines the network sysctl: ours are renamed to stay apart.
#pragma once
#include <stddef.h>

#define sysctlbyname rt_switch_sysctlbyname
#define sysctl rt_switch_sysctl

#define CTL_KERN 1
#define KERN_PROCARGS2 49
int sysctlbyname(const char *name, void *old, size_t *old_length, void *new_value, size_t new_length);
int sysctl(int *mib, unsigned count, void *old, size_t *old_length, void *new_value, size_t new_length);
