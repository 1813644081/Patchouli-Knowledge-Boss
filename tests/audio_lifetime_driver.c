/* Only the device-open boundary is replaced. Production worker/job code is real. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
static HANDLE entered,release_device;
static MMRESULT WINAPI blocked_open(LPHWAVEOUT out,UINT id,LPCWAVEFORMATEX format,DWORD_PTR callback,DWORD_PTR instance,DWORD flags)
{
    (void)out;(void)id;(void)format;(void)callback;(void)instance;(void)flags;
    SetEvent(entered);WaitForSingleObject(release_device,INFINITE);return MMSYSERR_BADDEVICEID;
}
#define waveOutOpen blocked_open
#include "../src/music_stream.c"
__declspec(dllexport) int lifetime_begin(const wchar_t *path,HANDLE ready,HANDLE release)
{entered=ready;release_device=release;return music_stream_start(path,NULL,false);}
__declspec(dllexport) int lifetime_queue(const wchar_t *path)
{music_stream_stop();return music_stream_start(path,NULL,true) && pending_job!=NULL;}
__declspec(dllexport) HANDLE lifetime_worker(void)
{
    HANDLE duplicate=NULL;
    if(worker) DuplicateHandle(GetCurrentProcess(),worker,GetCurrentProcess(),&duplicate,SYNCHRONIZE,FALSE,0);
    return duplicate;
}
__declspec(dllexport) int lifetime_detach(void)
{
    music_stream_shutdown();
    return !worker && !stop_event && !active_job && !pending_job && !music_stream_start(NULL,NULL,false);
}
