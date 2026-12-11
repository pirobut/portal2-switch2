// Switch-only additions around the game, chosen in the pre-game menu (launcher.c):
// loading boost: CPU boost mode (as official games use on loading screens) while
// no image has been presented for a while; FastLoad also slows the GPU down, so
// it ends as soon as images flow again. P2_CPU_BOOST=2 (whole game): during play the CPU is
// then set through clkrst to the rate FastLoad used (never higher), the GPU keeping its normal
// clock: the game is CPU bound. If clkrst refuses, FastLoad stays on for the whole game.
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include "switch_extras.h"

static double now_seconds(void) { return (double)armGetSystemTick() / (double)armGetSystemTickFreq(); }

// --- Loading boost -----------------------------------------------------------
static _Atomic double last_image;   // 0 until the first image: the start is a load too

// Current clock of a PCV module in MHz (read only, for the log); 0 if clkrst refuses.
static unsigned clock_mhz(PcvModuleId module) {
    static int ready = -1;
    if (ready < 0) ready = R_SUCCEEDED(clkrstInitialize());
    ClkrstSession session;
    u32 hz = 0;
    if (!ready || R_FAILED(clkrstOpenSession(&session, module, 3))) return 0;
    if (R_FAILED(clkrstGetClockRate(&session, &hz))) hz = 0;
    clkrstCloseSession(&session);
    return hz / 1000000;
}

static int always;   // P2_CPU_BOOST=2: boost for the whole game
static u32 normal_hz, boost_hz;   // CPU rate without / with FastLoad, read on this console
static int clock_refused;

static Result set_cpu_hz(u32 hz) {
    ClkrstSession session;
    Result rc = clkrstOpenSession(&session, PcvModuleId_CpuBus, 3);
    if (R_SUCCEEDED(rc)) { rc = clkrstSetClockRate(&session, hz); clkrstCloseSession(&session); }
    return rc;
}

// Whole game, during play: CPU kept at the FastLoad rate. Called every 100 ms; the system may
// put its own rate back (performance mode change), so it is set again when it drops.
static void hold_cpu_clock(void) {
    static int logged;
    // The PLL lands a little below the request (1523 asked, 1510 read): 3 % slack, or it is set every tick.
    if (clock_refused || !boost_hz || clock_mhz(PcvModuleId_CpuBus) * 100 >= boost_hz / 1000000 * 97) return;
    Result rc = set_cpu_hz(boost_hz);
    if (R_FAILED(rc)) clock_refused = 1;
    if (logged++ < 4 || R_FAILED(rc))
        fprintf(stderr, "[switch] processeur maintenu à %u MHz en jeu (%#x) : CPU %u MHz, GPU %u MHz%s\n",
                boost_hz / 1000000, rc, clock_mhz(PcvModuleId_CpuBus), clock_mhz(PcvModuleId_GPU),
                R_FAILED(rc) ? " -> refusé, boost FastLoad pour tout le jeu" : "");
}

static void set_boost(int on) {
    static int current, logged;
    if (on == current) return;
    current = on;
    Result rc = appletSetCpuBoostMode(on ? ApmCpuBoostMode_FastLoad : ApmCpuBoostMode_Normal);
    if (on && always && !boost_hz) {   // first FastLoad: learn the rate (sanity cap 2 GHz)
        svcSleepThread(50000000);
        u32 mhz = clock_mhz(PcvModuleId_CpuBus);
        if (mhz > normal_hz / 1000000 && mhz <= 2000) boost_hz = mhz * 1000000;
    }
    if (logged++ < 8 || R_FAILED(rc)) {
        svcSleepThread(50000000);   // let the new performance configuration apply
        fprintf(stderr, "[switch] boost processeur %s (%#x) : CPU %u MHz, GPU %u MHz\n",
                on ? (always ? "actif (tout le jeu)" : "actif (chargement)") : "arrêté", rc,
                clock_mhz(PcvModuleId_CpuBus), clock_mhz(PcvModuleId_GPU));
    }
}
static void boost_off(void) {   // hbmenu must not stay boosted
    set_boost(0);
    if (always && boost_hz && !clock_refused && normal_hz) set_cpu_hz(normal_hz);
}

// Loading = no image for 0.5 s; play again = 2 s without such a gap. Throttled GPU
// frames stay far below 0.5 s, so the boost cannot keep itself on during play.
static void *boost_watch(void *unused) {
    (void)unused;
    double last_gap = now_seconds();
    for (;;) {
        double now = now_seconds(), last = last_image;
        // Whole game: the CPU is already held at the FastLoad rate, so FastLoad only adds its slow
        // GPU (306 MHz); a shader-compile hitch in play (< 1.5 s) must not slow the next second.
        if (!last || now - last > (always ? 1.5 : 0.5)) last_gap = now;
        int loading = now - last_gap < (always ? 1.0 : 2.0);
        set_boost(loading || (always && clock_refused));
        if (always && !loading) hold_cpu_clock();
        svcSleepThread(100000000);
    }
    return NULL;
}

void switch_extras_start(void) {
    const char *boost = getenv("P2_CPU_BOOST");
    if (boost && !strcmp(boost, "0")) return;
    atexit(boost_off);
    always = boost && !strcmp(boost, "2");
    normal_hz = clock_mhz(PcvModuleId_CpuBus) * 1000000;
    pthread_t thread;
    if (pthread_create(&thread, NULL, boost_watch, NULL) == 0) pthread_detach(thread);
}

void switch_frame_presented(void) { last_image = now_seconds(); }

// --- Vibration -----------------------------------------------------------------
// switch-sdl2 2.28 never readies player 1's vibration (SWITCH_JoystickInit loops from pad 1)
// nor handheld mode, so the game's rumble went nowhere: talk to hid directly.
int switch_rumble(int pad, float strength) {
    HidNpadIdType id = pad == 0 && (hidGetNpadStyleSet(HidNpadIdType_Handheld) & HidNpadStyleTag_NpadHandheld)
                     ? HidNpadIdType_Handheld : (HidNpadIdType)pad;
    static const u32 order[] = {HidNpadStyleTag_NpadFullKey, HidNpadStyleTag_NpadHandheld, HidNpadStyleTag_NpadJoyDual,
                                HidNpadStyleTag_NpadJoyLeft, HidNpadStyleTag_NpadJoyRight};
    u32 styles = hidGetNpadStyleSet(id), style = 0;
    for (size_t i = 0; i < sizeof order / sizeof *order && !style; i++) style = styles & order[i];
    if (!style) return -1;
    static int ready_id = -1;   // shortcut: one cached controller, co-op re-inits on each switch (cheap, rare)
    static u32 ready_style;
    static HidVibrationDeviceHandle handles[2];
    static s32 count;
    if ((int)id != ready_id || style != ready_style) {
        count = style & (HidNpadStyleTag_NpadJoyLeft | HidNpadStyleTag_NpadJoyRight) ? 1 : 2;
        Result rc = hidInitializeVibrationDevices(handles, count, id, (HidNpadStyleTag)style);
        fprintf(stderr, "[rumble] pad %d npad %#x style %#x: %#x\n", pad, id, style, rc);
        if (R_FAILED(rc)) { ready_id = -1; return -1; }
        ready_id = id; ready_style = style;
    }
    float amp = strength < 0 ? 0 : strength > 1 ? 1 : strength;
    HidVibrationValue value = {amp, 160.0f, amp, 320.0f}, values[2] = {value, value};
    return R_FAILED(hidSendVibrationValues(handles, values, count)) ? -1 : 0;
}
