// Confinement of every file system access to sdmc:/switch/portal2 (kaiHEN has
// no sandbox: a stray write could reach the NAND). Makefile.switch2 links the
// newlib path functions through --wrap; each wrapper calls sdmc_guard_check.
#pragma once
#include <stddef.h>

#define SDMC_GUARD_ROOT "sdmc:/switch/portal2"

// Canonical "dev:/a/b" form of path ("." and ".." resolved, relative paths
// joined to cwd, "/x" taken on cwd's device). -1 if it cannot be resolved.
int sdmc_canon(const char *cwd, const char *path, char *out, size_t size);
// 1 if canonical is SDMC_GUARD_ROOT or below it.
int sdmc_allowed(const char *canonical);
// 1 if canonical is a strict parent of SDMC_GUARD_ROOT ("sdmc:/", "sdmc:/switch"):
// the wrappers report it as an existing directory without touching it.
int sdmc_ancestor(const char *canonical);
// Runs the canonicalization vectors; returns the number of failures.
int sdmc_guard_selftest(void);

#ifdef __SWITCH__
// Creates SDMC_GUARD_ROOT, makes it the working directory and points HOME,
// TMPDIR and the caches below it. 0 on success.
int sdmc_guard_init(void);
// 1 if path (as given to a libc call) stays inside SDMC_GUARD_ROOT; else logs
// the attempt to SDMC_GUARD_ROOT/blocked.log and returns 0.
int sdmc_guard_check(const char *op, const char *path);
#endif
