// A soft heartbeat while Link is about to die, and a lighter, quicker one while his stamina runs out
// (effects_heartbeat.c). Called on the game thread, once a frame in play.
#pragma once

// life and full_life: in quarter hearts. player_info: the game's PlayerInfo (guest address).
void effects_heartbeat_frame(int life, int full_life, unsigned long long player_info);
