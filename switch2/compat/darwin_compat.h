// Force-included (-include) in every runtime/ file of the Switch 2 build:
// the Darwin names the runtime uses that newlib/libnx lack, mapped onto
// Horizon. Implementations: switch2/compat.c.
#pragma once
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

// struct stat: Darwin st_*timespec, newlib st_*tim.
#define st_atimespec st_atim
#define st_mtimespec st_mtim
#define st_ctimespec st_ctim

// Clocks. libnx knows CLOCK_REALTIME and CLOCK_MONOTONIC only; every other
// id reads the monotonic tick counter. shortcut: the CPU-time clocks give
// wall time (frame statistics, guest clock()); per-thread CPU time would need
// svcGetInfo(InfoType_ThreadTickCount) if the game ever depends on it.
#ifndef CLOCK_PROCESS_CPUTIME_ID
#define CLOCK_PROCESS_CPUTIME_ID 2
#endif
#ifndef CLOCK_THREAD_CPUTIME_ID
#define CLOCK_THREAD_CPUTIME_ID 3
#endif
#ifndef CLOCK_MONOTONIC_RAW
#define CLOCK_MONOTONIC_RAW CLOCK_MONOTONIC
#endif
#define CLOCK_UPTIME_RAW CLOCK_MONOTONIC
int rt_switch_clock_gettime(clockid_t id, struct timespec *ts);
#define clock_gettime(id, ts) rt_switch_clock_gettime(id, ts)
static inline uint64_t clock_gettime_nsec_np(clockid_t id) {
    struct timespec ts;
    return rt_switch_clock_gettime(id, &ts) ? 0 : (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}
time_t timegm(struct tm *tm);

// pthread extensions of Darwin. Horizon threads keep the priority they were
// created with; names and QoS classes do not exist.
static inline int pthread_cond_timedwait_relative_np(pthread_cond_t *cond, pthread_mutex_t *mutex,
                                                     const struct timespec *relative) {
    struct timespec deadline;
    rt_switch_clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += relative->tv_sec;
    deadline.tv_nsec += relative->tv_nsec;
    if (deadline.tv_nsec >= 1000000000) deadline.tv_sec++, deadline.tv_nsec -= 1000000000;
    return pthread_cond_timedwait(cond, mutex, &deadline);
}
// newlib declares the two-argument glibc form; the runtime calls Darwin's.
static inline int rt_switch_pthread_setname_np(const char *name) { (void)name; return 0; }
#define pthread_setname_np(name) rt_switch_pthread_setname_np(name)
static inline int pthread_getschedparam(pthread_t thread, int *policy, struct sched_param *param) {
    (void)thread;
    *policy = SCHED_OTHER, param->sched_priority = 0;
    return 0;
}
static inline int pthread_setschedparam(pthread_t thread, int policy, const struct sched_param *param) {
    (void)thread, (void)policy, (void)param;
    return 0;
}
#define QOS_CLASS_USER_INTERACTIVE 0x21
static inline int pthread_attr_set_qos_class_np(pthread_attr_t *attr, int qos, int relative) {
    (void)attr, (void)qos, (void)relative;
    return 0;
}
static inline int pthread_set_qos_class_self_np(int qos, int relative) {
    (void)qos, (void)relative;
    return 0;
}

// Signals: newlib has no sigaction implementation (switch2/compat.c keeps
// the dispositions; Horizon never delivers signals).
#ifndef SA_RESTART
#define SA_RESTART 0x10000000
#endif

// Process / thread odds and ends Darwin has and newlib lacks. Horizon runs a
// single process: wait status bits never show up, load averages don't exist.
int pthread_main_np(void); // switch2/compat.c: main thread recorded at startup
void switch_set_main_thread(void); // the calling thread becomes pthread_main_np's main thread
// switch2/main_switch.c: "problem with your game copy" on screen, waits for +; NULL = engine fatal error
void switch_game_error_screen(const char *missing);
#ifndef WCONTINUED
#define WCONTINUED 8
#endif
#ifndef WCOREDUMP
#define WCOREDUMP(status) (((status) & 0x80) != 0)
#endif
#ifndef WIFCONTINUED
#define WIFCONTINUED(status) ((status) == 0xffff)
#endif
static inline int rt_switch_getloadavg(double *values, int count) { (void)values, (void)count; return -1; }
#define getloadavg(values, count) rt_switch_getloadavg(values, count)
static inline int rt_switch_getlogin_r(char *name, size_t size) {
    if (size < 7) return ERANGE;
    memcpy(name, "player", 7);
    return 0;
}
#define getlogin_r(name, size) rt_switch_getlogin_r(name, size)
