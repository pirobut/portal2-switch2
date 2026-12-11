// Switch 2: the executable is the NRO (switch2/compat.c).
#pragma once
#include <stdint.h>
int _NSGetExecutablePath(char *buffer, uint32_t *size);
