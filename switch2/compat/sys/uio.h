// newlib and libounce lack <sys/uio.h>; writev lives in switch2/compat.c.
#pragma once
#include <sys/_iovec.h>
#include <sys/types.h>

ssize_t writev(int fd, const struct iovec *iov, int count);
