// Implementations behind switch2/compat/*.h: the Darwin and POSIX calls of
// runtime/ that newlib/libnx do not provide, on Horizon.
#include "darwin_compat.h"
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <sys/mount.h>
#include <sys/statvfs.h>
#include <sys/uio.h>
#include <sys/sysctl.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <pwd.h>
#include <reent.h>
#include <unistd.h>
#include "sdmc_guard.h"
#include "static_symbols.h"

#undef clock_gettime
int rt_switch_clock_gettime(clockid_t id, struct timespec *ts) {
    if (id == CLOCK_REALTIME) return clock_gettime(CLOCK_REALTIME, ts);
    uint64_t ns = armTicksToNs(armGetSystemTick());
    ts->tv_sec = (time_t)(ns / 1000000000u);
    ts->tv_nsec = (long)(ns % 1000000000u);
    return 0;
}

// Days from 1970-01-01 to year/month/day (proleptic Gregorian; H. Hinnant's days_from_civil).
static int64_t days_from_civil(int64_t year, int64_t month, int64_t day) {
    year -= month <= 2;
    int64_t era = (year >= 0 ? year : year - 399) / 400, yoe = year - era * 400;
    int64_t doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

time_t timegm(struct tm *tm) {
    // Normalize the month first (tm_mon may be out of range, as mktime allows).
    int64_t year = (int64_t)tm->tm_year + 1900 + tm->tm_mon / 12, month = tm->tm_mon % 12;
    if (month < 0) month += 12, year--;
    int64_t seconds = days_from_civil(year, month + 1, 1) * 86400 + (int64_t)(tm->tm_mday - 1) * 86400
                    + (int64_t)tm->tm_hour * 3600 + (int64_t)tm->tm_min * 60 + tm->tm_sec;
    time_t value = (time_t)seconds;
    gmtime_r(&value, tm);   // normalized fields, wday and yday, as timegm does
    return value;
}

// Horizon delivers no signals: dispositions are only remembered (64 like
// Darwin/Linux; newlib's NSIG is smaller than the numbers the runtime uses).
enum { SIGNALS = 65 };
static struct sigaction dispositions[SIGNALS];
int sigaction(int signal, const struct sigaction *action, struct sigaction *old) {
    if (signal <= 0 || signal >= SIGNALS) { errno = EINVAL; return -1; }
    if (old) *old = dispositions[signal];
    if (action) dispositions[signal] = *action;
    return 0;
}

static unsigned core_count(void) {
    u64 mask = 0;
    if (R_FAILED(svcGetInfo(&mask, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0)) || !mask) return 1;
    return (unsigned)__builtin_popcountll(mask);
}

static u64 total_memory(void) {
    u64 total = 0;
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    return total;
}

long sysconf(int name) {
    switch (name) {
    case _SC_PAGESIZE: return 4096;
    case _SC_CLK_TCK: return 100;
    case _SC_OPEN_MAX: return 256;
    case _SC_NPROCESSORS_CONF: case _SC_NPROCESSORS_ONLN: return core_count();
    case _SC_PHYS_PAGES: return (long)(total_memory() / 4096);
    default: errno = EINVAL; return -1;
    }
}

static int sysctl_out(void *old, size_t *old_length, const void *value, size_t size) {
    if (old) {
        if (!old_length || *old_length < size) { errno = ENOMEM; return -1; }
        memcpy(old, value, size);
    }
    if (old_length) *old_length = size;
    return 0;
}

int sysctlbyname(const char *name, void *old, size_t *old_length, void *new_value, size_t new_length) {
    if (new_value || new_length) { errno = EPERM; return -1; }
    if (!strcmp(name, "hw.memsize")) {
        uint64_t value = total_memory();
        return sysctl_out(old, old_length, &value, sizeof(value));
    }
    if (!strcmp(name, "hw.logicalcpu") || !strcmp(name, "hw.ncpu") || !strcmp(name, "hw.activecpu")) {
        int32_t value = (int32_t)core_count();
        return sysctl_out(old, old_length, &value, sizeof(value));
    }
    if (!strcmp(name, "hw.l2cachesize") || !strcmp(name, "hw.perflevel0.l2cachesize")) {
        uint64_t value = UINT64_C(2) << 20;
        return sysctl_out(old, old_length, &value, sizeof(value));
    }
    errno = ENOENT;
    return -1;
}

int sysctl(int *mib, unsigned count, void *old, size_t *old_length, void *new_value, size_t new_length) {
    (void)mib, (void)count, (void)old, (void)old_length, (void)new_value, (void)new_length;
    errno = ENOENT;
    return -1;
}

int statfs(const char *path, struct statfs *buffer) {
    struct statvfs v;
    if (statvfs(path, &v)) return -1;   // statvfs is confined by switch2/sdmc_guard.c
    memset(buffer, 0, sizeof(*buffer));
    buffer->f_bsize = (uint32_t)v.f_bsize;
    buffer->f_blocks = v.f_blocks, buffer->f_bfree = v.f_bfree, buffer->f_bavail = v.f_bavail;
    buffer->f_files = v.f_files, buffer->f_ffree = v.f_ffree;
    buffer->f_fsid.val[0] = (int32_t)v.f_fsid;
    strcpy(buffer->f_fstypename, "exfat");
    return 0;
}

// The NRO's own path (argv[0] from the loader), or its expected place.
extern int __system_argc;     // libnx argvSetup
extern char **__system_argv;
int _NSGetExecutablePath(char *buffer, uint32_t *size) {
    const char *path = __system_argc > 0 && __system_argv[0] && *__system_argv[0] ? __system_argv[0]
                                                                                   : SDMC_GUARD_ROOT "/portal2.nro";
    size_t length = strlen(path) + 1;
    if (length > *size) { *size = (uint32_t)length; return -1; }
    memcpy(buffer, path, length);
    return 0;
}

static _Thread_local const char *dl_error;

static int compare_symbol(const void *key, const void *entry) {
    return strcmp((const char *)key, ((const RtStaticSymbol *)entry)->name);
}

void *dlopen(const char *path, int mode) {
    (void)mode;
    if (path && !strcmp(path, RT_STATIC_LIBRARY)) return (void *)rt_static_symbols;
    dl_error = "dynamic libraries are not available on Switch 2";
    return NULL;
}

void *dlsym(void *handle, const char *name) {
    if (handle != (void *)rt_static_symbols && handle != RTLD_DEFAULT) { dl_error = "invalid handle"; return NULL; }
    const RtStaticSymbol *found = bsearch(name, rt_static_symbols, rt_static_symbol_count, sizeof(*found), compare_symbol);
    if (!found) { dl_error = "symbol not in the static table"; return NULL; }
    return found->address;
}

int dlclose(void *handle) { (void)handle; return 0; }

char *dlerror(void) {
    const char *error = dl_error;
    dl_error = NULL;
    return (char *)error;
}

int dladdr(const void *address, Dl_info *info) { (void)address, (void)info; return 0; }

// pthread_main_np: libnx runs main() on the process's first thread, which also
// runs the constructors; remember it there.
static pthread_t main_thread;
__attribute__((constructor)) static void record_main_thread(void) { main_thread = pthread_self(); }
void switch_set_main_thread(void) { main_thread = pthread_self(); }   // main_switch.c's game thread

// libounce gives a thread without an explicit stack size 128 KiB
// (__syscall_thread_create), Linux and macOS 8 MiB. Mesa's threads (Zink's
// threaded context, shader compile queues running NAK) set no size: the first
// real shader overflowed them, a silent crash under kaiHEN, which delivers no
// exception. Linked with --wrap=pthread_create (Makefile.switch2), every
// thread of the program gets at least Linux's default; caller stacks are kept.
enum { MIN_THREAD_STACK = 8 << 20 };
int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg);
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg) {
    pthread_attr_t sized;
    if (attr) sized = *attr;
    else if (pthread_attr_init(&sized)) return __real_pthread_create(thread, attr, start, arg);
    size_t size = 0;
    void *own_stack = NULL;
    pthread_attr_getstacksize(&sized, &size);
    pthread_attr_getstackaddr(&sized, &own_stack);
    if (own_stack || size >= MIN_THREAD_STACK) return __real_pthread_create(thread, attr, start, arg);
    pthread_attr_setstacksize(&sized, MIN_THREAD_STACK);
    return __real_pthread_create(thread, &sized, start, arg);
}
int pthread_main_np(void) { return pthread_equal(pthread_self(), main_thread); }

// writev: one write per buffer; stops at the first short write like a short writev.
ssize_t writev(int fd, const struct iovec *iov, int count) {
    if (count < 0) { errno = EINVAL; return -1; }
    ssize_t total = 0;
    for (int i = 0; i < count; ++i) {
        if (!iov[i].iov_len) continue;
        ssize_t n = write(fd, iov[i].iov_base, iov[i].iov_len);
        if (n < 0) return total ? total : -1;
        total += n;
        if ((size_t)n < iov[i].iov_len) break;
    }
    return total;
}

// One process, no shell, pipes, FIFOs or signals on Horizon: these fail as on
// a system without them, and the guest takes its error path.
pid_t waitpid(pid_t pid, int *status, int options) { (void)pid, (void)status, (void)options; errno = ECHILD; return -1; }
int pipe(int fds[2]) { (void)fds; errno = ENOSYS; return -1; }
FILE *popen(const char *command, const char *mode) { (void)command, (void)mode; errno = ENOSYS; return NULL; }
int pclose(FILE *stream) { (void)stream; errno = ECHILD; return -1; }
int execv(const char *path, char *const argv[]) { (void)path, (void)argv; errno = ENOSYS; return -1; }
int execvp(const char *file, char *const argv[]) { (void)file, (void)argv; errno = ENOSYS; return -1; }
unsigned alarm(unsigned seconds) { (void)seconds; return 0; }
pid_t getppid(void) { return 1; }
int getpagesize(void) { return 0x1000; }
int flock(int fd, int operation) { (void)fd, (void)operation; return 0; }   // single process: never contended
// shortcut: no CPU time accounting on Horizon, all fields zero; fill from thread ticks if a caller needs it.
int getrusage(int who, struct rusage *usage) { (void)who; memset(usage, 0, sizeof(*usage)); return 0; }
// newlib's getentropy: Horizon's CSPRNG-seeded generator.
int _getentropy_r(struct _reent *r, void *buffer, size_t size) {
    if (size > 256) { r->_errno = EIO; return -1; }
    randomGet(buffer, size);
    return 0;
}

// Path calls newlib lacks. Each goes through the SD guard (logged, EACCES
// outside sdmc:/switch/portal2); FAT has no owners, FIFOs or per-fd times.
int mkfifo(const char *path, mode_t mode) {
    (void)mode;
    errno = sdmc_guard_check("mkfifo", path) ? ENOSYS : EACCES;
    return -1;
}
int chown(const char *path, uid_t owner, gid_t group) {
    (void)owner, (void)group;
    struct stat st;
    if (!sdmc_guard_check("chown", path)) { errno = EACCES; return -1; }
    return stat(path, &st);
}
int lchown(const char *path, uid_t owner, gid_t group) { return chown(path, owner, group); }
int faccessat(int dirfd, const char *path, int mode, int flags) {
    (void)flags;   // AT_EACCESS / AT_SYMLINK_NOFOLLOW: one user, no symlinks
    if (dirfd != AT_FDCWD) { errno = ENOSYS; return -1; }
    if (!sdmc_guard_check("faccessat", path)) { errno = EACCES; return -1; }
    return access(path, mode);
}
int futimes(int fd, const struct timeval times[2]) { (void)fd, (void)times; return 0; }

// The single user: "player", home in HOME (sdmc_guard_init sets it).
int getpwuid_r(uid_t uid, struct passwd *entry, char *buffer, size_t size, struct passwd **result) {
    const char *home = getenv("HOME") ? getenv("HOME") : SDMC_GUARD_ROOT;
    const char *strings[] = {"player", "", "", "player", home, "/bin/sh"};
    char **fields[] = {&entry->pw_name, &entry->pw_passwd, &entry->pw_comment, &entry->pw_gecos,
                       &entry->pw_dir, &entry->pw_shell};
    *result = NULL;
    size_t used = 0;
    for (size_t i = 0; i < sizeof(strings) / sizeof(*strings); ++i) {
        size_t length = strlen(strings[i]) + 1;
        if (size - used < length) return ERANGE;
        *fields[i] = memcpy(buffer + used, strings[i], length);
        used += length;
    }
    entry->pw_uid = uid, entry->pw_gid = 0;
    *result = entry;
    return 0;
}
