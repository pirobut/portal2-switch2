#include "sdmc_guard.h"
#include <stdio.h>
#include <string.h>

// Nintendo FS paths are at most 0x301 bytes: anything longer is refused.
enum { GUARD_PATH = 1024 };

// Appends the components of s to out[root..*len), resolving "." and "..".
static int append(char *out, size_t size, size_t root, size_t *len, const char *s) {
    while (*s) {
        while (*s == '/') s++;
        const char *end = s;
        while (*end && *end != '/') end++;
        size_t n = (size_t)(end - s);
        if (n == 0) break;
        if (n == 2 && s[0] == '.' && s[1] == '.') {
            while (*len > root && out[*len - 1] != '/') (*len)--;
            if (*len > root) (*len)--;
        } else if (!(n == 1 && s[0] == '.')) {
            if (*len + 1 + n >= size) return -1;
            out[(*len)++] = '/';
            memcpy(out + *len, s, n);
            *len += n;
        }
        s = end;
    }
    return 0;
}

int sdmc_canon(const char *cwd, const char *path, char *out, size_t size) {
    if (!path || !*path || strchr(path, '\\')) return -1;
    const char *colon = strchr(path, ':'), *slash = strchr(path, '/');
    const char *device, *base = "", *rest = path;
    size_t device_len;
    if (colon && (!slash || colon < slash)) {           // "dev:/..."
        if (colon[1] != '/') return -1;                 // "dev:rel": refused
        device = path, device_len = (size_t)(colon - path), rest = colon + 1;
    } else {                                            // on cwd's device
        const char *cwd_colon = cwd ? strchr(cwd, ':') : NULL;
        if (!cwd_colon || cwd_colon[1] != '/') return -1;
        device = cwd, device_len = (size_t)(cwd_colon - cwd);
        if (path[0] != '/') base = cwd_colon + 1;
    }
    if (device_len == 0 || device_len + 2 >= size) return -1;
    memcpy(out, device, device_len);
    out[device_len] = ':';
    size_t root = device_len + 1, len = root;
    if (append(out, size, root, &len, base) || append(out, size, root, &len, rest)) return -1;
    if (len == root) out[len++] = '/';
    out[len] = '\0';
    return 0;
}

int sdmc_allowed(const char *canonical) {
    static const char root[] = SDMC_GUARD_ROOT;
    size_t n = sizeof root - 1;
    return strncmp(canonical, root, n) == 0 && (canonical[n] == '\0' || canonical[n] == '/');
}

int sdmc_ancestor(const char *canonical) {
    static const char root[] = SDMC_GUARD_ROOT;
    size_t n = strlen(canonical);
    if (n && canonical[n - 1] == '/') n--;   // "sdmc:/" is the device root
    return n < sizeof root - 1 && strncmp(canonical, root, n) == 0 && root[n] == '/';
}

int sdmc_guard_selftest(void) {
    static const struct { const char *cwd, *path, *canonical; int allowed; } cases[] = {
        {"sdmc:/switch/portal2", "sdmc:/switch/portal2/a.txt", "sdmc:/switch/portal2/a.txt", 1},
        {"sdmc:/switch/portal2", "sdmc:/switch/portal2", "sdmc:/switch/portal2", 1},
        {"sdmc:/switch/portal2", "a/b", "sdmc:/switch/portal2/a/b", 1},
        {"sdmc:/switch/portal2", "./a/../b", "sdmc:/switch/portal2/b", 1},
        {"sdmc:/switch/portal2", "/switch/portal2/x", "sdmc:/switch/portal2/x", 1},
        {"sdmc:/switch/portal2", "//switch//portal2///a//", "sdmc:/switch/portal2/a", 1},
        {"sdmc:/", "switch/portal2/save", "sdmc:/switch/portal2/save", 1},
        {"sdmc:/switch/portal2", "../portal2x/a", "sdmc:/switch/portal2x/a", 0},
        {"sdmc:/switch/portal2", "/switch/portal2/../../atmosphere", "sdmc:/atmosphere", 0},
        {"sdmc:/switch/portal2", "sdmc:/switch/portal20", "sdmc:/switch/portal20", 0},
        {"sdmc:/switch/portal2", "../../../../..", "sdmc:/", 0},
        {"sdmc:/switch/portal2", "sdmc:/", "sdmc:/", 0},
        {"sdmc:/switch/portal2", "bis:/system", "bis:/system", 0},
        {"sdmc:/switch/portal2", "system:/x", "system:/x", 0},
        {"sdmc:/switch/portal2", "SDMC:/switch/portal2/x", "SDMC:/switch/portal2/x", 0},
        {"sdmc:/switch/portal2", "sdmc:switch/portal2", NULL, 0},
        {"sdmc:/switch/portal2", "sdmc:/switch\\portal2", NULL, 0},
        {"sdmc:/switch/portal2", "", NULL, 0},
        {"sdmc:/switch/portal2", ":/switch/portal2", NULL, 0},
        {NULL, "a", NULL, 0},
    };
    int failures = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char out[GUARD_PATH];
        int ok = sdmc_canon(cases[i].cwd, cases[i].path, out, sizeof out) == 0;
        int pass = cases[i].canonical ? ok && strcmp(out, cases[i].canonical) == 0
                                        && sdmc_allowed(out) == cases[i].allowed
                                      : !ok;
        if (!pass) {
            fprintf(stderr, "sdmc_guard: case %zu (%s) failed\n", i, cases[i].path);
            failures++;
        }
    }
    static const struct { const char *canonical; int ancestor; } parents[] = {
        {"sdmc:/", 1}, {"sdmc:/switch", 1}, {"sdmc:/switch/portal2", 0}, {"sdmc:/switch/portal2/a", 0},
        {"sdmc:/swi", 0}, {"sdmc:/switch/portal", 0}, {"sdmc:/atmosphere", 0}, {"bis:/", 0},
    };
    for (size_t i = 0; i < sizeof parents / sizeof parents[0]; i++)
        if (sdmc_ancestor(parents[i].canonical) != parents[i].ancestor) {
            fprintf(stderr, "sdmc_guard: ancestor case %s failed\n", parents[i].canonical);
            failures++;
        }
    return failures;
}

#ifdef SDMC_GUARD_MAIN   // host check: make -f Makefile.switch2 guard-check
int main(void) {
    int failures = sdmc_guard_selftest();
    printf("sdmc_guard: %d failure(s)\n", failures);
    return failures != 0;
}
#endif

#ifdef __SWITCH__
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/reent.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <unistd.h>
#include <utime.h>

int __real__open_r(struct _reent *r, const char *path, int flags, int mode);
int __real__stat_r(struct _reent *r, const char *path, struct stat *st);
int __real__unlink_r(struct _reent *r, const char *path);
int __real__rename_r(struct _reent *r, const char *from, const char *to);
int __real__link_r(struct _reent *r, const char *from, const char *to);
int __real__rmdir_r(struct _reent *r, const char *path);
int __real_lstat(const char *restrict path, struct stat *restrict st);
int __real_mkdir(const char *path, mode_t mode);
DIR *__real_opendir(const char *path);
int __real_rmdir(const char *path);
int __real_chdir(const char *path);
int __real_chmod(const char *path, mode_t mode);
int __real_truncate(const char *path, off_t length);
int __real_utime(const char *path, const struct utimbuf *times);
int __real_utimes(const char *path, const struct timeval times[2]);
int __real_statvfs(const char *path, struct statvfs *buf);
int __real_symlink(const char *target, const char *path);
ssize_t __real_readlink(const char *restrict path, char *restrict buf, size_t size);
char *__real_getcwd(char *buf, size_t size);

static void log_blocked(const char *op, const char *path) {
    int fd = __real__open_r(_REENT, SDMC_GUARD_ROOT "/blocked.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) return;
    char line[GUARD_PATH + 64];
    int n = snprintf(line, sizeof line, "BLOCKED %s %s\n", op, path ? path : "(null)");
    if (n > 0) write(fd, line, (size_t)n < sizeof line ? (size_t)n : sizeof line - 1);
    close(fd);
}

int sdmc_guard_check(const char *op, const char *path) {
    char cwd[GUARD_PATH], canonical[GUARD_PATH];
    const char *base = __real_getcwd(cwd, sizeof cwd);
    if (sdmc_canon(base, path, canonical, sizeof canonical) == 0 && sdmc_allowed(canonical)) return 1;
    log_blocked(op, path);
    return 0;
}

// Parent of the root (Mesa creates its cache dir one component at a time).
static int guard_ancestor(const char *path) {
    char cwd[GUARD_PATH], canonical[GUARD_PATH];
    return sdmc_canon(__real_getcwd(cwd, sizeof cwd), path, canonical, sizeof canonical) == 0 &&
           sdmc_ancestor(canonical);
}
static int ancestor_stat(struct stat *st) {
    memset(st, 0, sizeof *st);
    st->st_mode = S_IFDIR | 0755;
    return 0;
}

#define GUARD(op, path) sdmc_guard_check(op, path)
#define GUARD2(op, a, b) (sdmc_guard_check(op, a) && sdmc_guard_check(op, b))
#define DENY_R(r) ((r)->_errno = EACCES, -1)
#define DENY(value) (errno = EACCES, (value))

int __wrap__open_r(struct _reent *r, const char *path, int flags, int mode) {
    // OunceVK reads its GPU debug sync flags outside the root: read the copy inside it.
    if (path && (flags & O_ACCMODE) == O_RDONLY && !strcmp(path, "sdmc:/config/ouncevk/debug-sync.txt"))
        path = SDMC_GUARD_ROOT "/ouncevk-debug-sync.txt";
    return GUARD("open", path) ? __real__open_r(r, path, flags, mode) : DENY_R(r);
}
int __wrap__stat_r(struct _reent *r, const char *path, struct stat *st) {
    if (guard_ancestor(path)) return ancestor_stat(st);
    return GUARD("stat", path) ? __real__stat_r(r, path, st) : DENY_R(r);
}
int __wrap__unlink_r(struct _reent *r, const char *path) {
    return GUARD("unlink", path) ? __real__unlink_r(r, path) : DENY_R(r);
}
// Horizon's RenameFile refuses an existing destination where POSIX replaces it:
// runtime/procfs.c regenerates /proc files this way (tier0's /proc/cpuinfo).
int __wrap__rename_r(struct _reent *r, const char *from, const char *to) {
    if (!GUARD2("rename", from, to)) return DENY_R(r);
    struct stat source, target;
    if (strcmp(from, to) && !__real__stat_r(r, from, &source) && !S_ISDIR(source.st_mode) &&
        !__real__stat_r(r, to, &target) && !S_ISDIR(target.st_mode) && __real__unlink_r(r, to))
        return -1;
    return __real__rename_r(r, from, to);
}
int __wrap__link_r(struct _reent *r, const char *from, const char *to) {
    return GUARD2("link", from, to) ? __real__link_r(r, from, to) : DENY_R(r);
}
int __wrap__rmdir_r(struct _reent *r, const char *path) {
    return GUARD("rmdir", path) ? __real__rmdir_r(r, path) : DENY_R(r);
}
int __wrap_lstat(const char *restrict path, struct stat *restrict st) {
    if (guard_ancestor(path)) return ancestor_stat(st);
    return GUARD("lstat", path) ? __real_lstat(path, st) : DENY(-1);
}
int __wrap_mkdir(const char *path, mode_t mode) {
    if (guard_ancestor(path)) return errno = EEXIST, -1;
    return GUARD("mkdir", path) ? __real_mkdir(path, mode) : DENY(-1);
}
// devkitA64's newlib builds mkdtemp without HAVE_MKDIR, so it always fails
// (ENOSYS): runtime/procfs.c needs it for the generated /proc files.
uint64_t randomGet64(void);   // libnx (libounce.a)
char *__wrap_mkdtemp(char *template) {
    static const char letters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    size_t length = strlen(template);
    if (length < 6 || strcmp(template + length - 6, "XXXXXX")) return errno = EINVAL, NULL;
    for (int attempt = 0; attempt < 100; attempt++) {
        uint64_t bits = randomGet64();
        for (size_t i = length - 6; i < length; i++, bits /= 62) template[i] = letters[bits % 62];
        if (!__wrap_mkdir(template, 0700)) return template;
        if (errno != EEXIST) return NULL;
    }
    return errno = EEXIST, NULL;
}
DIR *__wrap_opendir(const char *path) {
    return GUARD("opendir", path) ? __real_opendir(path) : DENY((DIR *)NULL);
}
int __wrap_rmdir(const char *path) {
    return GUARD("rmdir", path) ? __real_rmdir(path) : DENY(-1);
}
int __wrap_chdir(const char *path) {
    return GUARD("chdir", path) ? __real_chdir(path) : DENY(-1);
}
int __wrap_chmod(const char *path, mode_t mode) {
    return GUARD("chmod", path) ? __real_chmod(path, mode) : DENY(-1);
}
int __wrap_truncate(const char *path, off_t length) {
    return GUARD("truncate", path) ? __real_truncate(path, length) : DENY(-1);
}
int __wrap_utime(const char *path, const struct utimbuf *times) {
    return GUARD("utime", path) ? __real_utime(path, times) : DENY(-1);
}
int __wrap_utimes(const char *path, const struct timeval times[2]) {
    return GUARD("utimes", path) ? __real_utimes(path, times) : DENY(-1);
}
int __wrap_statvfs(const char *path, struct statvfs *buf) {
    return GUARD("statvfs", path) ? __real_statvfs(path, buf) : DENY(-1);
}
int __wrap_symlink(const char *target, const char *path) {
    return GUARD2("symlink", target, path) ? __real_symlink(target, path) : DENY(-1);
}
ssize_t __wrap_readlink(const char *restrict path, char *restrict buf, size_t size) {
    return GUARD("readlink", path) ? __real_readlink(path, buf, size) : DENY(-1);
}

// The game sees device-less paths ("/switch/portal2/..."): Source treats only
// a leading '/' as absolute, and newlib resolves such paths on the default
// device, sdmc (sdmc_guard_init chdirs there). getcwd and realpath drop the
// "sdmc:" prefix; every other wrapper accepts both forms.
static char *strip_sdmc(char *path) {
    if (path && !strncmp(path, "sdmc:/", 6)) memmove(path, path + 5, strlen(path + 5) + 1);
    return path;
}
char *__wrap_getcwd(char *buf, size_t size) { return strip_sdmc(__real_getcwd(buf, size)); }
// FAT has no symlinks: the lexical canonical form is the real path once it exists.
char *__wrap_realpath(const char *restrict path, char *restrict resolved) {
    char cwd[GUARD_PATH], canonical[GUARD_PATH];
    struct stat st;
    if (!path) return DENY((char *)NULL);
    if (!__real_getcwd(cwd, sizeof cwd) || sdmc_canon(cwd, path, canonical, sizeof canonical)) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    if (!sdmc_allowed(canonical)) {
        log_blocked("realpath", path);
        return DENY((char *)NULL);
    }
    if (__real__stat_r(_REENT, canonical, &st)) return NULL;
    strip_sdmc(canonical);
    if (!resolved) return strdup(canonical);
    if (strlen(canonical) >= PATH_MAX) { errno = ENAMETOOLONG; return NULL; }
    return strcpy(resolved, canonical);
}

// Network: no socket is ever created (offline build, Steam stubbed).
int __wrap_socket(int domain, int type, int protocol) {
    (void)domain, (void)type, (void)protocol;
    log_blocked("socket", "network disabled");
    return DENY(-1);
}
int __wrap_connect(int fd, const struct sockaddr *address, socklen_t length) {
    (void)fd, (void)address, (void)length;
    log_blocked("connect", "network disabled");
    return DENY(-1);
}
int __wrap_socketpair(int domain, int type, int protocol, int fds[2]) {
    (void)domain, (void)type, (void)protocol, (void)fds;
    log_blocked("socketpair", "network disabled");
    return DENY(-1);
}

int sdmc_guard_init(void) {
    static const char *const dirs[] = {SDMC_GUARD_ROOT, SDMC_GUARD_ROOT "/home", SDMC_GUARD_ROOT "/tmp",
                                       SDMC_GUARD_ROOT "/cache"};
    for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
        struct stat st;
        if (stat(dirs[i], &st) == 0 ? !S_ISDIR(st.st_mode) : mkdir(dirs[i], 0777) != 0) return -1;
    }
    if (chdir(SDMC_GUARD_ROOT)) return -1;
    setenv("HOME", SDMC_GUARD_ROOT "/home", 1);
    setenv("TMPDIR", SDMC_GUARD_ROOT "/tmp", 1);
    setenv("XDG_CACHE_HOME", SDMC_GUARD_ROOT "/cache", 1);
    setenv("XDG_CONFIG_HOME", SDMC_GUARD_ROOT "/home", 1);
    setenv("XDG_DATA_HOME", SDMC_GUARD_ROOT "/home", 1);
    return 0;
}
#endif
