// Sound straight to the PS5's audio output, for the time the player character is on foot: a helper thread inside the
// game (cave/outplay.c, block in out_block.h) plays 48 kHz stereo PCM from a ring this payload fills.
#pragma once
#include <stdint.h>
#include <sys/types.h>
#include "game_hook.h"

void foot_audio_init(log_fn log);
/* One step towards a running output thread with an open port; never waits. 1 = it can play, 0 = not yet,
   -1 = not possible in this game process (logged once). */
int foot_audio_ready(pid_t pid);
/* Stereo frames queued and not yet played, -1 when nothing can be written right now. */
long foot_audio_fill(void);
/* Queues n stereo frames (16-bit). Only after foot_audio_fill returned 0 or more, and at most 8192 frames ahead. */
void foot_audio_write(const int16_t *frames, uint32_t n);
