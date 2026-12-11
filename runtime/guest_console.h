// Console variables and commands of the guest game, called from the host
// (iOS touch controls, Switch GameShare coop). Game thread only, guest lock held.
#pragma once
#include "rt.h"

// ICvar from libvstdlib.so: its interface name ("VEngineCvar007" for Portal 2,
// "VEngineCvar004" for HL2) and the vtable slot of FindCommandBase (14 for
// Portal 2, 11 for HL2). Once; 1 if found.
int rt_console_attach(CPU *c, const char *cvar_interface, unsigned find_command_base);
// 0: not attached yet; 1: attached; -1: ICvar not found.
int rt_console_state(void);
// The guest ConVar of that name, or 0.
uint32_t rt_console_find(CPU *c, const char *name);
const char *rt_console_string(uint32_t convar);
// 1 if the variable reads back the value.
int rt_console_set(CPU *c, uint32_t convar, const char *value);
// Runs "command arg arg…" through the ConCommand's callback; 1 if it ran.
int rt_console_run(CPU *c, const char *line);
