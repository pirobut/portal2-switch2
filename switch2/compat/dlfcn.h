// Switch 2: no dynamic loader. dlopen succeeds only for RT_STATIC_LIBRARY,
// whose dlsym looks up the symbols linked into the NRO that a generated table
// lists (the iOS Steam stub, runtime/ios/steam_stub*.c); any other library
// is absent, so callers take their fallback (OpenGL instead of Metal...).
#pragma once
#define RT_STATIC_LIBRARY "switch2:static"
#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_LOCAL 4
#define RTLD_GLOBAL 8
#define RTLD_DEFAULT ((void *)-2)

typedef struct {
    const char *dli_fname;
    void *dli_fbase;
    const char *dli_sname;
    void *dli_saddr;
} Dl_info;

void *dlopen(const char *path, int mode);
void *dlsym(void *handle, const char *name);
int dlclose(void *handle);
char *dlerror(void);
int dladdr(const void *address, Dl_info *info);
