// NRO de test du rendu Vulkan : Direct3D 9 de DXVK (deps/dxvk, natif arm64)
// sur NVK (OunceVK), fenêtre SDL2 Vulkan. Efface l'écran d'une couleur qui
// change et dessine un triangle (shaders fixed-function générés par DXVK,
// compilés par NVK). Journal : sdmc:/switch/portal2/dxvk-test.log (+ le
// journal de DXVK à côté). + pour quitter.
#define SDL_MAIN_HANDLED
#include <switch.h>
#include <SDL.h>
#include <d3d9.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <exception>
#include "util/util_error.h"   // dxvk::DxvkError (deps/dxvk/src)
extern "C" {
#include "sdmc_guard.h"
}

static FILE *out;

// Étapes écrites puis fermées une à une : un plantage n'emporte rien. Le
// premier passage a lieu dans un constructeur sans priorité : après celui de
// mimalloc (libounce, prioritaire ; allouer avant lui tue le NRO), avant
// ceux de DXVK (lié après ce fichier).
static int guard_ok = -1;
static void mark(const char *what) {
    if (guard_ok != 0) return;
    FILE *f = fopen("dxvk-steps.log", "a");
    if (f) { fprintf(f, "%s\n", what); fclose(f); }
}
__attribute__((constructor)) static void early(void) {
    guard_ok = sdmc_guard_init();
    FILE *f = guard_ok == 0 ? fopen("dxvk-steps.log", "w") : NULL;
    if (f) { fputs("1 constructeur (avant DXVK)\n", f); fclose(f); }
}
[[noreturn]] static void on_terminate(void) {
    std::exception_ptr e = std::current_exception();
    try { if (e) std::rethrow_exception(e); mark("terminate sans exception"); }
    catch (const dxvk::DxvkError &error) { mark(("terminate DxvkError: " + error.message()).c_str()); }
    catch (const std::exception &error) { mark((std::string("terminate std::exception: ") + error.what()).c_str()); }
    catch (...) { mark("terminate: exception inconnue"); }
    _exit(3);
}

// libounce donne 128 Kio aux threads sans taille ; DXVK (std::thread) n'en
// donne pas : même parade que switch2/compat.c pour le jeu (8 Mio minimum).
extern "C" int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
extern "C" int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg) {
    enum { MIN_STACK = 8 << 20 };
    pthread_attr_t own;
    size_t size = 0;
    if (attr) pthread_attr_getstacksize(attr, &size);
    if (size >= MIN_STACK) return __real_pthread_create(thread, attr, start, arg);
    if (attr) own = *attr; else pthread_attr_init(&own);
    pthread_attr_setstacksize(&own, MIN_STACK);
    int rc = __real_pthread_create(thread, &own, start, arg);
    if (!attr) pthread_attr_destroy(&own);
    return rc;
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static int fail(const char *what, long code) {
    fprintf(out, "FAIL %s (%#lx)\n", what, code);
    fclose(out);
    SDL_Quit();
    return 1;
}

struct Vertex { float x, y, z, rhw; DWORD color; };

int main(void) {
    if (guard_ok != 0) return 1;   // rien ne tourne sans la garde (initialisée dans early())
    mark("2 main");
    std::set_terminate(on_terminate);
    freopen("dxvk-stderr.log", "w", stderr);   // DXVK écrit aussi sur stderr
    out = fopen("dxvk-test.log", "w");
    if (!out) { mark("fopen dxvk-test.log a échoué"); return 1; }
    setvbuf(out, NULL, _IOLBF, 0);
    setenv("DXVK_WSI_DRIVER", "SDL2", 1);
    setenv("DXVK_LOG_PATH", SDMC_GUARD_ROOT, 0);
    setenv("DXVK_LOG_LEVEL", "info", 0);

    SDL_SetMainReady();
    mark("3 SDL_Init");
    if (SDL_Init(SDL_INIT_VIDEO)) return fail(SDL_GetError(), 0);
    SDL_DisplayMode mode = {};
    SDL_GetDesktopDisplayMode(0, &mode);
    int w = mode.w > 0 ? mode.w : 1920, h = mode.h > 0 ? mode.h : 1080;
    SDL_Window *window = SDL_CreateWindow("dxvk", 0, 0, w, h, SDL_WINDOW_VULKAN);
    if (!window) return fail(SDL_GetError(), 0);
    fprintf(out, "window %dx%d\n", w, h);

    mark("4 Direct3DCreate9");
    IDirect3D9 *d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d) return fail("Direct3DCreate9", 0);
    D3DADAPTER_IDENTIFIER9 id = {};
    d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id);
    fprintf(out, "adapter: %s (vendor %#lx device %#lx)\n", id.Description, (long)id.VendorId, (long)id.DeviceId);

    D3DPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth = w;
    pp.BackBufferHeight = h;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = reinterpret_cast<HWND>(window);
    pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;   // mesure sans vsync
    mark("5 CreateDevice");
    IDirect3DDevice9 *device = nullptr;
    HRESULT hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, pp.hDeviceWindow,
                                   D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &device);
    if (FAILED(hr) || !device) return fail("CreateDevice", hr);
    fprintf(out, "CreateDevice OK\n");

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    double start = now(), last = start;
    unsigned frame = 0, last_frame = 0;
    for (; appletMainLoop(); frame++) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {}

        float t = (float)(now() - start);
        DWORD background = D3DCOLOR_XRGB((int)(127 + 127 * sinf(t)), 40, (int)(127 + 127 * cosf(t)));
        device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, background, 1.0f, 0);
        device->BeginScene();
        float cx = w * 0.5f, cy = h * 0.5f, r = h * 0.35f;
        Vertex tri[3];
        for (int i = 0; i < 3; i++) {
            float a = t + i * 2.0943951f;
            tri[i] = {cx + r * cosf(a), cy + r * sinf(a), 0.5f, 1.0f,
                      i == 0 ? D3DCOLOR_XRGB(255, 0, 0) : i == 1 ? D3DCOLOR_XRGB(0, 255, 0) : D3DCOLOR_XRGB(0, 0, 255)};
        }
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, tri, sizeof(Vertex));
        device->EndScene();
        hr = device->Present(nullptr, nullptr, nullptr, nullptr);
        if (FAILED(hr)) { fprintf(out, "Present %#lx at frame %u\n", (long)hr, frame); break; }

        if (frame < 3) { fprintf(out, "frame %u presented\n", frame); mark("6 image présentée"); }
        double n = now();
        if (n - last >= 2.0) {
            fprintf(out, "fps %.1f (frame %u)\n", (frame - last_frame) / (n - last), frame);
            last = n;
            last_frame = frame;
        }
    }
    fprintf(out, "%u frames in %.1f s\n", frame, now() - start);
    device->Release();
    d3d->Release();
    SDL_DestroyWindow(window);
    SDL_Quit();
    fprintf(out, "exit OK\n");
    fclose(out);
    return 0;
}
