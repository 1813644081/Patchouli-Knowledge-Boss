#pragma once

#include <stdbool.h>
#include <stddef.h>

enum {
    MUSIC_MISSING_OPENING = 1 << 0,
    MUSIC_MISSING_FINAL = 1 << 1,
    MUSIC_PLAYING_OPENING = 1 << 2,
    MUSIC_PLAYING_FINAL = 1 << 3,
    MUSIC_DEVICE_ERROR = 1 << 4
};

bool music_stream_start(const wchar_t *opening_path, const wchar_t *final_path, bool start_final);
void music_stream_enter_final(void);
void music_stream_stop(void);
/* Final DLL unload: cancel, discard restart, transfer remaining cleanup to worker. */
void music_stream_shutdown(void);
unsigned music_stream_events(unsigned *device_error);
