#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "music_stream.h"

enum {
    SAMPLE_RATE = 44100,
    CHANNELS = 2,
    BUFFER_FRAMES = SAMPLE_RATE / 50,
    BUFFER_COUNT = 4,
    FADE_FRAMES = SAMPLE_RATE * 9 / 10,
    MAX_WAVE_BYTES = 64 * 1024 * 1024
};

typedef struct {
    unsigned char *wave;
    const int16_t *samples;
    uint32_t loop_start, loop_end, position;
} Track;

typedef struct {
    Track opening, final;
    unsigned fade_position;
    bool playing_final;
} Mix;

static HANDLE worker, stop_event;
typedef struct {wchar_t *opening,*final;HANDLE cancel;HMODULE module;volatile LONG references;bool start_final;} MusicJob;
static MusicJob *active_job,*pending_job;
static bool shutting_down;
static void free_job(MusicJob *job)
{
    if (job && InterlockedDecrement(&job->references)==0) {
        if (job->cancel) CloseHandle(job->cancel);
        free(job->opening);free(job->final);free(job);
    }
}

/* Called on the game thread; the worker owns its buffers until it exits. */
static void reap_music(void)
{
    if (!worker || WaitForSingleObject(worker,0)!=WAIT_OBJECT_0) return;
    CloseHandle(worker);
    worker=NULL; stop_event=NULL;
    free_job(active_job);active_job=NULL;
}
#if PATCHOULI_PLAYER
static volatile LONG final_requested;
#else
static volatile LONG final_requested, events, output_error;
#endif

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static Track load_track(const wchar_t *path)
{
    if (!path || !*path) return (Track){0};
    FILE *file = _wfopen(path, L"rb");
    if (!file) return (Track){0};
    long size = -1;
    if (!fseek(file, 0, SEEK_END)) size = ftell(file);
    unsigned char *wave = NULL;
    if (size >= 12 && size <= MAX_WAVE_BYTES && !fseek(file, 0, SEEK_SET)) {
        wave = malloc((size_t)size);
        if (wave && fread(wave, 1, (size_t)size, file) != (size_t)size) {
            free(wave);
            wave = NULL;
        }
    }
    fclose(file);
    if (!wave) return (Track){0};

    uint32_t riff_size = le32(wave + 4);
    Track track = {.wave = wave};
    bool pcm_stereo = false,malformed=false,has_format=false,has_data=false;
    uint32_t frames = 0;
    uint32_t loop_start = 0, loop_end = 0;
    if (riff_size >= 4 && riff_size <= (uint32_t)size - 8 &&
        !memcmp(wave, "RIFF", 4) && !memcmp(wave + 8, "WAVE", 4)) {
        uint32_t end = riff_size + 8;
        uint32_t pos=12;
        for (; end - pos >= 8;) {
            const unsigned char *chunk = wave + pos;
            uint32_t length = le32(chunk + 4);
            const unsigned char *data = chunk + 8;
            pos += 8;
            if (length > end - pos || (length == end - pos && (length & 1))) {malformed=true;break;}
            if (!memcmp(chunk, "fmt ", 4) && length >= 16) {
                if (has_format) {malformed=true;break;}has_format=true;
                pcm_stereo = le32(data) == 0x00020001 && le32(data + 4) == SAMPLE_RATE &&
                             le32(data + 8)==SAMPLE_RATE*4 && le32(data + 12) == 0x00100004;
            } else if (!memcmp(chunk, "data", 4) && length % 4 == 0) {
                if (has_data) {malformed=true;break;}has_data=true;
                track.samples = (const int16_t *)data;
                frames = length / 4;
            } else if (!memcmp(chunk, "smpl", 4) && length >= 60 && le32(data + 28) &&
                       le32(data + 40) == 0 && le32(data + 48) < UINT32_MAX) {
                loop_start = le32(data + 44);
                loop_end = le32(data + 48) + 1;
            }
            pos += length + (length & 1);
        }
        if (pos!=end) malformed=true;
    }
    if (malformed || !pcm_stereo || !frames) {
        free(wave);
        return (Track){0};
    }
    track.loop_end = frames;
    if (loop_start < loop_end && loop_end <= frames) {
        track.loop_start = loop_start;
        track.loop_end = loop_end;
    }
    return track;
}

static const int16_t *track_frame(Track *track)
{
    uint32_t frame = track->position++;
    if (track->position == track->loop_end) track->position = track->loop_start;
    return track->samples + frame * CHANNELS;
}

static int16_t mix_sample(float value)
{
    if (value > INT16_MAX) return INT16_MAX;
    if (value < INT16_MIN) return INT16_MIN;
    return (int16_t)lrintf(value);
}

static void render(Mix *mix, int16_t *output, unsigned frames, bool enter_final)
{
    for (unsigned i = 0; i < frames; ++i, output += CHANNELS) {
        if (mix->playing_final) {
            const int16_t *next = track_frame(&mix->final);
            output[0] = next[0];
            output[1] = next[1];
        } else {
            const int16_t *current = track_frame(&mix->opening);
            if (!enter_final || !mix->final.samples) {
                output[0] = current[0];
                output[1] = current[1];
                continue;
            }
            const int16_t *next = track_frame(&mix->final);
            float angle = 1.57079632679f * mix->fade_position / (FADE_FRAMES - 1);
            float gain_out = cosf(angle);
            float gain_in = sinf(angle);
            output[0] = mix_sample(gain_out * current[0] + gain_in * next[0]);
            output[1] = mix_sample(gain_out * current[1] + gain_in * next[1]);
            if (++mix->fade_position == FADE_FRAMES) mix->playing_final = true;
        }
    }
}

static MMRESULT queue_buffer(HWAVEOUT device, WAVEHDR *header, Mix *mix, bool *contains_final)
{
    render(mix, (int16_t *)header->lpData, BUFFER_FRAMES,
           InterlockedCompareExchange(&final_requested, 0, 0) != 0);
#if !PATCHOULI_PLAYER
    *contains_final = mix->playing_final;
#endif
    return waveOutWrite(device, header, sizeof *header);
}

static MMRESULT play(Mix *mix,HANDLE cancel)
{
    HANDLE completed = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!completed) return MMSYSERR_NOMEM;
    const WAVEFORMATEX format = {
        WAVE_FORMAT_PCM, CHANNELS, SAMPLE_RATE, SAMPLE_RATE * CHANNELS * sizeof(int16_t),
        CHANNELS * sizeof(int16_t), 16, 0
    };
    HWAVEOUT device;
    MMRESULT error = waveOutOpen(&device, WAVE_MAPPER, &format, (DWORD_PTR)completed, 0, CALLBACK_EVENT);
    if (error) {
        CloseHandle(completed);
        return error;
    }
    int16_t pcm[BUFFER_COUNT][BUFFER_FRAMES * CHANNELS];
    WAVEHDR headers[BUFFER_COUNT] = {0};
#if !PATCHOULI_PLAYER
    bool contains_final[BUFFER_COUNT];
    LONG reported = 0;
#endif
    unsigned prepared = 0;
    unsigned next = 0;
    for (unsigned i = 0; i < BUFFER_COUNT && !error; ++i) {
        headers[i].lpData = (char *)pcm[i];
        headers[i].dwBufferLength = sizeof pcm[i];
        error = waveOutPrepareHeader(device, &headers[i], sizeof headers[i]);
        if (!error) {
            ++prepared;
#if PATCHOULI_PLAYER
        error = queue_buffer(device, &headers[i], mix, NULL);
#else
            error = queue_buffer(device, &headers[i], mix, &contains_final[i]);
#endif
        }
    }

    HANDLE wait_handles[] = {cancel, completed};
    while (!error) {
        DWORD reason = WaitForMultipleObjects(2, wait_handles, FALSE, INFINITE);
        if (reason == WAIT_OBJECT_0) break;
        if (reason != WAIT_OBJECT_0 + 1) {
            error = MMSYSERR_ERROR;
            break;
        }
        while (headers[next].dwFlags & WHDR_DONE) {
            if (WaitForSingleObject(cancel,0)==WAIT_OBJECT_0) break;
#if !PATCHOULI_PLAYER
            LONG playing = contains_final[next] ? MUSIC_PLAYING_FINAL : MUSIC_PLAYING_OPENING;
            if (!(reported & playing)) {
                InterlockedOr(&events, playing);
                reported |= playing;
            }
#endif
#if PATCHOULI_PLAYER
            error = queue_buffer(device, &headers[next], mix, NULL);
#else
            error = queue_buffer(device, &headers[next], mix, &contains_final[next]);
#endif
            if (error) break;
            next = (next + 1) % BUFFER_COUNT;
        }
    }

    waveOutReset(device);
    for (unsigned i = 0; i < prepared; ++i) {
        /* A driver may still own this buffer after reset. Keep the worker's
         * stack, headers and PCM alive until it releases each one. */
        while (waveOutUnprepareHeader(device, &headers[i], sizeof headers[i])==WAVERR_STILLPLAYING)
            WaitForSingleObject(completed,25);
    }
    while (waveOutClose(device)==WAVERR_STILLPLAYING) WaitForSingleObject(completed,25);
    CloseHandle(completed);
    return error;
}

static DWORD WINAPI run_music(void *argument)
{
    MusicJob *job=argument;
    const HMODULE module=job->module;
    Mix mix = {.opening = load_track(job->opening), .final = load_track(job->final)};
#if !PATCHOULI_PLAYER
    if (!mix.opening.samples) InterlockedOr(&events, MUSIC_MISSING_OPENING);
    if (!mix.final.samples) InterlockedOr(&events, MUSIC_MISSING_FINAL);
#endif
    mix.playing_final = !mix.opening.samples || (job->start_final && mix.final.samples);
    if ((mix.opening.samples || mix.final.samples) && WaitForSingleObject(job->cancel, 0) == WAIT_TIMEOUT) {
#if PATCHOULI_PLAYER
        (void)play(&mix,job->cancel);
#else
        MMRESULT error = play(&mix,job->cancel);
        if (error) {
            InterlockedExchange(&output_error, (LONG)error);
            InterlockedOr(&events, MUSIC_DEVICE_ERROR);
        }
#endif
    }
    free(mix.opening.wave);
    free(mix.final.wave);
    free_job(job); /* worker reference, independent of the game-thread owner */
    /* Releasing the code reference and exiting must be one OS operation:
     * a normal FreeLibrary followed by return could execute an unloaded epilogue. */
    FreeLibraryAndExitThread(module,0);
}

static bool launch_job(MusicJob *job)
{
#if !PATCHOULI_PLAYER
    InterlockedExchange(&events, 0);
#endif
    InterlockedExchange(&final_requested, 0);
    stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!stop_event) {free_job(job);return false;}
    job->cancel=stop_event;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCWSTR)(uintptr_t)run_music,&job->module)) {
        stop_event=NULL;free_job(job);return false;
    }
    active_job=job;InterlockedIncrement(&job->references);
    worker = CreateThread(NULL, 0, run_music, job, 0, NULL);
    if (worker) return true;
    const HMODULE module=job->module;
    stop_event = NULL;
    free_job(job);free_job(active_job);active_job=NULL;
    FreeLibrary(module);
    return false;
}
bool music_stream_start(const wchar_t *opening_path, const wchar_t *final_path, bool start_final)
{
    if (shutting_down) return false;
    reap_music();
    if (worker && WaitForSingleObject(stop_event,0)!=WAIT_OBJECT_0) return true;
    if ((opening_path && wcslen(opening_path)>=32767) || (final_path && wcslen(final_path)>=32767)) return false;
    MusicJob *job=calloc(1,sizeof *job);if (!job) return false;
    job->references=1;
    job->start_final=start_final;
    job->opening=opening_path ? _wcsdup(opening_path) : NULL;
    job->final=final_path ? _wcsdup(final_path) : NULL;
    if ((opening_path && !job->opening) || (final_path && !job->final)) {free_job(job);return false;}
    if (worker) {free_job(pending_job);pending_job=job;return true;}
    free_job(pending_job);pending_job=NULL;
    return launch_job(job);
}

void music_stream_enter_final(void)
{
    /* The old worker may still be cancelling while this encounter's restart
     * is queued. launch_job resets the worker signal; persist the transition
     * on the game-thread-owned queued job as well. */
    if (pending_job) pending_job->start_final=true;
    InterlockedExchange(&final_requested, 1);
}

void music_stream_stop(void)
{
    free_job(pending_job);pending_job=NULL;
    if (worker) SetEvent(stop_event);
    reap_music();
}

void music_stream_shutdown(void)
{
    shutting_down=true;
    free_job(pending_job);pending_job=NULL;
    if (worker) {
        SetEvent(stop_event);
        /* A handle may be closed while the thread is running. Its job/cancel
         * and DLL reference remain owned by that thread until it really exits. */
        CloseHandle(worker);worker=NULL;stop_event=NULL;
        MusicJob *job=active_job;active_job=NULL;free_job(job);
    }
}

unsigned music_stream_events(unsigned *device_error)
{
    reap_music();
#if PATCHOULI_PLAYER
    const LONG result = 0;
#else
    LONG result = InterlockedExchange(&events, 0);
    if ((result & MUSIC_DEVICE_ERROR) && device_error) *device_error = (unsigned)InterlockedCompareExchange(&output_error, 0, 0);
#endif
    if (!worker && pending_job) {MusicJob *next=pending_job;pending_job=NULL;launch_job(next);}
    return (unsigned)result;
}
