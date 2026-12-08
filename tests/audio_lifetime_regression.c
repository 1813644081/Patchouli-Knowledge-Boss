/* Real LoadLibrary/FreeLibrary and a blocked native worker: no game or playback. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#define check(c) do{if(!(c)){fprintf(stderr,"FAIL audio-lifetime %d: %s (Win32 %lu)\n",__LINE__,#c,(unsigned long)GetLastError());exit(1);}}while(0)
typedef int (*Begin)(const wchar_t *,HANDLE,HANDLE);
typedef int (*Queue)(const wchar_t *);
typedef HANDLE (*Worker)(void);
typedef int (*Detach)(void);
int main(void)
{
    wchar_t library[32768],wave_path[32768];
    check(GetFullPathNameW(L"build/audio-lifetime-driver.dll",32768,library,NULL));
    check(GetFullPathNameW(L"build/audio-lifetime-fixture.wav",32768,wave_path,NULL));
    uint8_t wave[60]={0};memcpy(wave,"RIFF",4);*(uint32_t *)(wave+4)=52;memcpy(wave+8,"WAVEfmt ",8);
    *(uint32_t *)(wave+16)=16;*(uint32_t *)(wave+20)=0x00020001;*(uint32_t *)(wave+24)=44100;
    *(uint32_t *)(wave+28)=176400;*(uint32_t *)(wave+32)=0x00100004;memcpy(wave+36,"data",4);*(uint32_t *)(wave+40)=16;
    FILE *file=_wfopen(wave_path,L"wb");check(file && fwrite(wave,1,60,file)==60 && !fclose(file));
    DWORD first_handles=0,last_handles=0;
    for(unsigned i=0;i<8;++i) {
        HANDLE entered=CreateEventW(NULL,TRUE,FALSE,NULL),release=CreateEventW(NULL,TRUE,FALSE,NULL);check(entered && release);
        HMODULE module=LoadLibraryW(library);check(module);
        Begin begin=(Begin)GetProcAddress(module,"lifetime_begin");Queue queue=(Queue)GetProcAddress(module,"lifetime_queue");
        Worker worker=(Worker)GetProcAddress(module,"lifetime_worker");Detach detach=(Detach)GetProcAddress(module,"lifetime_detach");
        check(begin && queue && worker && detach && begin(wave_path,entered,release));
        HANDLE thread=worker();check(thread && WaitForSingleObject(entered,2000)==WAIT_OBJECT_0);
        const bool completed_first=i%3==0;
        if(completed_first) {SetEvent(release);check(WaitForSingleObject(thread,2000)==WAIT_OBJECT_0);}
        else if(i&1u) check(queue(wave_path));
        const ULONGLONG started=GetTickCount64();check(detach());check(GetTickCount64()-started<250);
        check(FreeLibrary(module)); /* no DLL callback may be called after this */
        if(!completed_first) check(GetModuleHandleW(library)!=NULL);
        SetEvent(release);check(WaitForSingleObject(thread,2000)==WAIT_OBJECT_0);check(CloseHandle(thread));
        for(unsigned retry=0;retry<200 && GetModuleHandleW(library);++retry) Sleep(5);
        check(!GetModuleHandleW(library));check(CloseHandle(entered) && CloseHandle(release));
        check(GetProcessHandleCount(GetCurrentProcess(),&last_handles));if(!i)first_handles=last_handles;
    }
    check(last_handles<=first_handles+2 && DeleteFileW(wave_path));
    puts("PASS: eight real DLL load/unload cycles; blocked driver retains code/jobs/cancel until release; nonblocking detach; completed worker and queued restart cleanup; actual DLL retirement; no growing handle count; no playback");return 0;
}
