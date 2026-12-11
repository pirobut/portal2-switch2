// Minimal Switch 2 NRO (build/switch2/portal2-test.nro): checks the file
// confinement, the network lock, SDL2 and a desktop OpenGL 2.1 compatibility
// context from OunceVK before the game is linked. Results go to
// sdmc:/switch/portal2/test.log; the screen is green if every check passed,
// red otherwise. Plus quits.
#define SDL_MAIN_HANDLED
#include <switch.h>
#include <SDL.h>
#include <GL/gl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include <sys/stat.h>
#include "hostmem.h"
#include "sdmc_guard.h"

static FILE *out;
static int failures;

static void expect(int ok, const char *what) {
    fprintf(out, "%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}

static void check_confinement(void) {
    expect(sdmc_guard_selftest() == 0, "path canonicalization vectors");
    errno = 0;
    FILE *f = fopen("sdmc:/p2_guard_probe.txt", "w");
    expect(!f && errno == EACCES, "write to sdmc:/ blocked");
    if (f) fclose(f);
    errno = 0;
    expect(mkdir(SDMC_GUARD_ROOT "/../p2_guard_dir", 0777) != 0 && errno == EACCES, "mkdir escaping with .. blocked");
    errno = 0;
    f = fopen("bis:/p2_guard_probe", "r");
    expect(!f && errno == EACCES, "NAND device (bis:) blocked");
    if (f) fclose(f);
    errno = 0;
    expect(rename("test.log", "/test.log") != 0 && errno == EACCES, "rename out of the root blocked");
    expect(socket(AF_INET, SOCK_STREAM, 0) == -1, "network disabled");
}

static void log_info(const char *name, u32 id) {
    u64 value = 0;
    Result rc = svcGetInfo(&value, id, CUR_PROCESS_HANDLE, 0);
    fprintf(out, "%s %#llx (rc %#x)\n", name, (unsigned long long)value, (unsigned)rc);
}

// The guest window of runtime/rt.c as switch2/hostmem.c builds it.
static void check_memory(void) {
    log_info("alias_region_base", InfoType_AliasRegionAddress);
    log_info("alias_region_size", InfoType_AliasRegionSize);
    log_info("total_memory", InfoType_TotalMemorySize);
    log_info("used_memory", InfoType_UsedMemorySize);
    log_info("system_resource_size", InfoType_SystemResourceSizeTotal);
    fprintf(out, "svcMapPhysicalMemory hinted %d\n", envIsSyscallHinted(0x2C));
    fprintf(out, "heap_override %d (%#llx), host_heap %#llx\n", hostmem_heap.override,
            (unsigned long long)hostmem_heap.override_size, (unsigned long long)hostmem_heap.size);
    fprintf(out, "override_address %#llx heap_base %#llx (rc %#x)\n", (unsigned long long)hostmem_heap.override_address,
            (unsigned long long)hostmem_heap.heap_base, (unsigned)hostmem_heap.base_rc);
    fprintf(out, "top block type %#x %#llx+%#llx (rc %#x), set_heap_size rc %#x\n", (unsigned)hostmem_heap.block_type,
            (unsigned long long)hostmem_heap.block_address, (unsigned long long)hostmem_heap.block_size,
            (unsigned)hostmem_heap.query_rc, (unsigned)hostmem_heap.set_rc);
    const size_t size = (UINT64_C(1) << 32) + 0x10000;
    uint8_t *w = mmap(NULL, size, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    expect(w != MAP_FAILED, "reserve 4 GiB guest window in the alias region");
    if (w == MAP_FAILED) return;
    fprintf(out, "window %p\n", (void *)w);
    int ok = mprotect(w + 0x10000000, 0x400000, PROT_READ | PROT_WRITE) == 0;
    expect(ok, "back 4 MiB at guest 0x10000000");
    if (ok) {
        int zero = w[0x10000000] == 0 && w[0x103fffff] == 0;
        w[0x10000000] = 0xab, w[0x103fffff] = 0xcd;
        expect(zero && w[0x10000000] == 0xab && w[0x103fffff] == 0xcd, "backed pages zeroed and writable");
        expect(mprotect(w + 0x10000000, 0x1000, PROT_READ) == 0 && w[0x10000000] == 0xab, "read-only page keeps its data");
        expect(mprotect(w + 0x10000000, 0x1000, PROT_NONE) == 0, "PROT_NONE on a backed page");
    }
    ok = mprotect(w + 0x40000000, 0x20000000, PROT_READ | PROT_WRITE) == 0;
    expect(ok && w[0x40000000] == 0 && w[0x5fffffff] == 0, "back 512 MiB at guest 0x40000000");
    log_info("used_memory_512", InfoType_UsedMemorySize);
    ok = mprotect(w + 0xfffff000, 0x1000, PROT_READ | PROT_WRITE) == 0;
    expect(ok && w[0xfffffff0] == 0, "back the page below 4 GiB (return sentinel)");
    uint8_t *fixed = mmap(w + 0x21000000, 0x10000, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0);
    expect(fixed == w + 0x21000000 && fixed[0xffff] == 0, "MAP_FIXED anonymous mapping");
    FILE *f = fopen("map_probe.bin", "wb");
    if (f) { fputs("portal2-map", f); fclose(f); }
    int fd = open("map_probe.bin", O_RDONLY);
    uint8_t *mapped = fd < 0 ? MAP_FAILED
        : mmap(w + 0x21010000, 0x1000, PROT_READ, MAP_FIXED | MAP_PRIVATE, fd, 0);
    expect(mapped != MAP_FAILED && !memcmp(mapped, "portal2-map", 11) && mapped[11] == 0
           && lseek(fd, 0, SEEK_CUR) == 0, "file mapping, file offset unchanged");
    if (fd >= 0) close(fd);
    remove("map_probe.bin");
    expect(mmap(w + 0x21000000, 0x20000, PROT_NONE, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0) == w + 0x21000000,
           "discard back to PROT_NONE");
    log_info("used_memory_after", InfoType_UsedMemorySize);
    expect(munmap(w, size) == 0, "release the window");
}

int main(void) {
    if (sdmc_guard_init()) return 1;   // nothing else runs without the guard
    out = fopen("test.log", "w");
    if (!out) return 1;
    check_confinement();
    fflush(out);
    check_memory();
    fflush(out);

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)) {
        fprintf(out, "FAIL SDL_Init: %s\n", SDL_GetError());
        fclose(out);
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_Window *window = SDL_CreateWindow("portal2", 0, 0, 1280, 720, SDL_WINDOW_OPENGL);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : NULL;
    expect(context != NULL, "desktop GL 2.1 compatibility context");
    if (!context) {
        fprintf(out, "SDL: %s\n", SDL_GetError());
        fclose(out);
        SDL_Quit();
        return 1;
    }
    fprintf(out, "GL_VENDOR %s\nGL_RENDERER %s\nGL_VERSION %s\n", (const char *)glGetString(GL_VENDOR),
            (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION));
    fprintf(out, "%d failure(s)\n", failures);
    fflush(out);

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    for (unsigned frame = 0; appletMainLoop(); frame++) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_CONTROLLERDEVICEADDED) SDL_GameControllerOpen(event.cdevice.which);
            if (event.type == SDL_CONTROLLERBUTTONDOWN) fprintf(out, "controller button %d\n", event.cbutton.button);
        }
        float pulse = (float)(frame % 120) / 120.0f;
        if (failures) glClearColor(0.5f + 0.5f * pulse, 0.05f, 0.05f, 1.0f);
        else glClearColor(0.05f, 0.5f + 0.5f * pulse, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        SDL_GL_SwapWindow(window);
    }
    fprintf(out, "exit: loop left\n"), fflush(out);
    SDL_GL_DeleteContext(context);
    fprintf(out, "exit: GL context deleted\n"), fflush(out);
    SDL_DestroyWindow(window);
    SDL_Quit();
    fprintf(out, "exit: SDL_Quit done\n");
    fclose(out);
    return 0;
}

// libnx exit hook, before services and the SD card are closed.
void userAppExit(void) {
    hostmem_exit();
    FILE *f = fopen("exit.log", "w");
    if (f) {
        fprintf(f, "hostmem_exit: heap restore rc %#x\n", (unsigned)hostmem_heap.restore_rc);
        fclose(f);
    }
}
