#pragma once
// Switch-only additions around the game (switch2/switch_extras.c), chosen in the pre-game menu.
// P2_CPU_BOOST (default on): CPU boost mode while the game is loading. Called once from main.
void switch_extras_start(void);
// Each presented image (sdl_video.c GL_SwapWindow): tells loading from play.
void switch_frame_presented(void);
// Vibration of controller `pad` (SDL instance id = npad No1..No8), strength 0..1 (0 stops). 0 on success.
int switch_rumble(int pad, float strength);
