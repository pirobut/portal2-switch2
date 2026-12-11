// Switch 2: newlib declares the *_l functions in the standard headers
// (with _GNU_SOURCE), where Darwin gathers them in <xlocale.h>.
#pragma once
#include <ctype.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
