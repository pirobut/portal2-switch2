// Switch 2: no network interfaces (offline build); getifaddrs fails.
#pragma once
#include <errno.h>
#include <stddef.h>
#include <sys/socket.h>

struct ifaddrs {
    struct ifaddrs *ifa_next;
    char *ifa_name;
    unsigned int ifa_flags;
    struct sockaddr *ifa_addr, *ifa_netmask, *ifa_dstaddr;
    void *ifa_data;
};
static inline int getifaddrs(struct ifaddrs **list) { *list = NULL; errno = ENOSYS; return -1; }
static inline void freeifaddrs(struct ifaddrs *list) { (void)list; }
