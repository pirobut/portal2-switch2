// Switch 2: Darwin statfs over newlib statvfs (switch2/compat.c); the SD card
// is reported as exFAT.
#pragma once
#include <stdint.h>

#define MNT_RDONLY      0x00000001
#define MNT_SYNCHRONOUS 0x00000002
#define MNT_NOEXEC      0x00000004
#define MNT_NOSUID      0x00000008
#define MNT_NODEV       0x00000010
#define MNT_NOATIME     0x10000000

typedef struct { int32_t val[2]; } fsid_t;
struct statfs {
    uint32_t f_bsize;
    uint64_t f_blocks, f_bfree, f_bavail, f_files, f_ffree;
    fsid_t f_fsid;
    uint32_t f_flags;
    char f_fstypename[16];
};
int statfs(const char *path, struct statfs *buffer);
