// Local split screen coop started from the game's Co-op menu (switch2/coop.c).
#pragma once
#include "rt.h"

// Each SDL_PollEvent of the game (runtime/sdl_input.c), game thread.
void switch_coop_poll(CPU *c);
