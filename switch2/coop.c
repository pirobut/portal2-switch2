// Local coop from the game's own menu: Co-op > Standard mode (or Split screen).
// Two players on this console, each with their own controller, in vertical split screen.
//
// In the Linux build the Split screen button calls an empty function (client.so 0x1634db90,
// the BtnPlaySplitscreen branch of CStartCoopGame::OnCommand, client_so.068.c), and
// Standard mode only opens the Steam friends list; both are wrapped (--wrap in
// Makefile.switch2). The console's controller screen then asks for two controllers and
// the coop hub is loaded in split screen: controller 1 is player 1, controller 2 player 2.
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include "coop.h"
#include "guest_console.h"
#include "sdmc_guard.h"

static int requested;

void __real_fn_1634db90(CPU *c);
void __wrap_fn_1634db90(CPU *c) {
    fprintf(stderr, "[coop] Coop > Écran partagé : coop local à 2 manettes\n");
    requested = 1;
    __real_fn_1634db90(c);
}

// CCoopMode::OnCommand (client.so 0x1637e630, client_so.063.c).
void __real_fn_1637e630(CPU *c);
void __wrap_fn_1637e630(CPU *c) {
    uint32_t command = R32(c->esp + 8);   // OnCommand(this, const char *command), after the return address
    if (command >= 0x10000 && !strcmp(GPTR(command), "OpenStandardCoopDialog")) {
        fprintf(stderr, "[coop] Coop > Mode standard : coop local à 2 manettes\n");
        requested = 1;
    }
    __real_fn_1637e630(c);
}

// Two half-width views side by side, player 2 on the right (Portal 2 PC: ss_splitmode 2).
// ss_map runs from the command buffer (exec), not from inside the game's input poll.
static void load_coop_map(CPU *c) {
    static const char path[] = SDMC_GUARD_ROOT "/game/portal2/cfg/coop_local.cfg";
    FILE *file = fopen(path, "w");
    if (!file) { fprintf(stderr, "[coop] %s : écriture impossible\n", path); return; }
    fputs("ss_splitmode 2\nss_verticalsplit 1\nss_map mp_coop_lobby_3\n", file);
    fclose(file);
    if (!rt_console_attach(c, "VEngineCvar007", 14)) { fprintf(stderr, "[coop] console du jeu introuvable\n"); return; }
    if (rt_console_run(c, "exec coop_local")) fprintf(stderr, "[coop] carte mp_coop_lobby_3 en écran partagé\n");
}

void switch_coop_poll(CPU *c) {
    if (requested != 1) return;
    requested = 2;
    // Console's controller screen: two players, each with a controller (a Pro Controller,
    // a pair of Joy-Con, or one Joy-Con held sideways). Player n = SDL device n-1.
    HidLaControllerSupportArg arg;
    HidLaControllerSupportResultInfo info = {0};
    hidLaCreateControllerSupportArg(&arg);
    arg.hdr.player_count_min = 2, arg.hdr.player_count_max = 2;
    Result rc = hidLaShowControllerSupport(&info, &arg);
    fprintf(stderr, "[coop] manettes : rc %#x, %d joueur(s)\n", rc, info.player_count);
    load_coop_map(c);
}
