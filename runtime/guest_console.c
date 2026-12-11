// Guest console access (guest_console.h). ICvar comes from CreateInterface of
// libvstdlib.so; FindCommandBase returns a ConCommandBase, checked by name
// (vptr, m_pNext, m_bRegistered, m_pszName at +12) before any use.
// ConVar: IConVar::SetValue(const char *) is the 1st entry of the IConVar table
// (at +24 in ConVar), the value is read back in m_pszString (+36) of the
// parent (+28). ConCommand: callback at +24, flags at +32 (bit 1: callback with
// arguments, bit 2: interface); CCommand = argc, length of argv[0], two
// 512-byte buffers, 64 pointers.
#include <stdio.h>
#include <string.h>
#include "guest_console.h"
#include "modules.h"

static uint32_t icvar;   // 0: not yet; 1: not found
static unsigned find_slot;

static uint32_t guest_text(const char *text) {
    uint32_t address = rt_alloc((uint32_t)strlen(text) + 1);
    if (address) memcpy(GPTR(address), text, strlen(text) + 1);
    return address;
}
static int plausible(uint32_t address) { return address >= 0x10000 && address < RT_IMPORT_BASE - 64; }

int rt_console_attach(CPU *c, const char *cvar_interface, unsigned find_command_base) {
    if (!icvar) {
        const GuestModule *vstdlib = rt_find_module("libvstdlib.so");
        uint32_t create = vstdlib ? rt_module_symbol(vstdlib, "CreateInterface") : 0;
        uint32_t text = create ? guest_text(cvar_interface) : 0;
        uint32_t args[2] = {text, 0};
        icvar = text ? rt_invoke(c, create, args, 2) : 0;
        rt_free(text);
        if (!icvar) icvar = 1;
        find_slot = find_command_base;
    }
    return icvar > 1;
}
int rt_console_state(void) { return !icvar ? 0 : icvar > 1 ? 1 : -1; }

static uint32_t find_base(CPU *c, const char *name) {
    if (icvar <= 1) return 0;
    uint32_t text = guest_text(name);
    if (!text) return 0;
    uint32_t args[2] = {icvar, text};
    uint32_t base = rt_invoke(c, R32(R32(icvar) + find_slot * 4), args, 2);
    rt_free(text);
    if (!plausible(base) || !plausible(R32(base + 12)) || strcmp(GPTR(R32(base + 12)), name)) return 0;
    return base;
}

uint32_t rt_console_find(CPU *c, const char *name) {
    uint32_t base = find_base(c, name);
    return base && plausible(R32(base + 28)) ? base : 0;
}
const char *rt_console_string(uint32_t convar) {
    uint32_t text = R32(R32(convar + 28) + 36);
    return plausible(text) ? GPTR(text) : "";
}
int rt_console_set(CPU *c, uint32_t convar, const char *value) {
    uint32_t text = guest_text(value);
    if (!text) return 0;
    uint32_t args[2] = {convar + 24, text};
    rt_invoke(c, R32(R32(convar + 24)), args, 2);
    rt_free(text);
    return !strcmp(rt_console_string(convar), value);
}

int rt_console_run(CPU *c, const char *line) {
    enum { ARGV = 64, LENGTH = 512, SIZE = 8 + 2 * LENGTH + 4 * ARGV };
    char name[64] = {0};
    sscanf(line, "%63s", name);
    if (!name[0] || strlen(line) >= LENGTH) return 0;
    uint32_t base = find_base(c, name);
    if (!base) { fprintf(stderr, "[console] commande %s introuvable\n", name); return 0; }
    uint32_t callback = R32(base + 24); uint8_t bits = *(uint8_t *)GPTR(base + 32);
    if (!plausible(callback) || (bits & 4)) { fprintf(stderr, "[console] commande %s : rappel inattendu\n", name); return 0; }
    uint32_t command = rt_alloc(SIZE);
    if (!command) return 0;
    memset(GPTR(command), 0, SIZE);
    char *full = GPTR(command + 8), *argv = GPTR(command + 8 + LENGTH);
    snprintf(full, LENGTH, "%s", line);
    // Words split on spaces, each ending with a zero in m_pArgvBuffer.
    uint32_t argc = 0, at = 0;
    for (const char *p = line; *p && argc < ARGV;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        W32(command + 8 + 2 * LENGTH + 4 * argc, command + 8 + LENGTH + at);
        while (*p && *p != ' ' && at < LENGTH - 1) argv[at++] = *p++;
        argv[at++] = 0; ++argc;
    }
    W32(command, argc); W32(command + 4, (uint32_t)strlen(name));
    fprintf(stderr, "[console] commande %s\n", line);
    if (bits & 2) rt_invoke(c, callback, &command, 1); else rt_invoke(c, callback, NULL, 0);
    rt_free(command);
    return 1;
}
