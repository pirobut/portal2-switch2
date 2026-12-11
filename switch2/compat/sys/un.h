// libounce's BSD sockets have no <sys/un.h>. Layout of FreeBSD/Darwin; the
// guard refuses every socket anyway (switch2/sdmc_guard.c).
#pragma once
#include <sys/socket.h>

struct sockaddr_un {
    unsigned char sun_len;
    sa_family_t sun_family;
    char sun_path[104];
};
