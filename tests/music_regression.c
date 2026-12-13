/* Actual parser/mixer/thread lifecycle; fake only the unavailable output device. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#undef assert
#define assert(c) do {if (!(c)) {fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c);exit(1);}} while (0)
static HANDLE device_entered,device_release;
static volatile LONG block_device;
static MMRESULT WINAPI fake_wave_open(LPHWAVEOUT out,UINT id,LPCWAVEFORMATEX format,DWORD_PTR callback,DWORD_PTR instance,DWORD flags)
{
    (void)out;(void)id;(void)format;(void)callback;(void)instance;(void)flags;
    SetEvent(device_entered);
    if (InterlockedCompareExchange(&block_device,0,0)) WaitForSingleObject(device_release,3000);
    return MMSYSERR_BADDEVICEID;
}
#define waveOutOpen fake_wave_open
#include "../src/music_stream.c"
#include "../src/audio_paths.h"
static void u32(unsigned char *p,uint32_t n) {p[0]=n;p[1]=n>>8;p[2]=n>>16;p[3]=n>>24;}
static void write_bytes(const wchar_t *path,const void *bytes,size_t length)
{FILE *f=_wfopen(path,L"wb");assert(f);assert(fwrite(bytes,1,length,f)==length);assert(!fclose(f));}
static void supplied_originals(void)
{
    const wchar_t *opening=L"assets\\audio\\source\\bgm\\patchouli-bgm-locked-girl.wav";
    const wchar_t *final=L"assets\\audio\\source\\bgm\\patchouli-bgm.wav";
    Track first=load_track(opening),second=load_track(final);
    assert(first.wave && first.samples && first.loop_start<first.loop_end);
    assert(second.wave && second.samples && second.loop_start<second.loop_end);
    const uint32_t end=first.loop_end;first.position=end-1;
    assert(track_frame(&first)==first.samples+(end-1)*CHANNELS);
    assert(first.position==first.loop_start);
    assert(track_frame(&first)==first.samples+first.loop_start*CHANNELS);
    assert(first.position==first.loop_start+1);
    Mix mix={.opening=first,.final=second};
    int16_t *pcm=calloc(2u*(FADE_FRAMES+BUFFER_FRAMES),sizeof *pcm);assert(pcm);
    render(&mix,pcm,FADE_FRAMES+BUFFER_FRAMES,true);assert(mix.playing_final);
    assert(mix.final.position>0 && mix.final.position<mix.final.loop_end);
    free(pcm);free(first.wave);free(second.wave);
    const wchar_t *files[]={L"bgm\\patchouli-bgm-locked-girl",L"bgm\\patchouli-bgm",L"cues\\phase",L"cues\\exit",
        L"cues\\bolt_flower",L"cues\\bolt_cross",L"cues\\bolt_levels",L"cues\\spell",L"fallback\\cast",L"fallback\\exit"};
    for (unsigned i=0;i<sizeof files/sizeof files[0];++i) {
        wchar_t absolute[AUDIO_PATH_CAP],shorter[AUDIO_PATH_CAP],relative[200],command[AUDIO_PATH_CAP+100];
        swprintf(relative,200,L"assets\\audio\\source\\%ls.wav",files[i]);assert(GetFullPathNameW(relative,AUDIO_PATH_CAP,absolute,NULL));
        assert(audio_mci_path(absolute,shorter,AUDIO_PATH_CAP));
        swprintf(command,AUDIO_PATH_CAP+100,L"open \"%ls\" type waveaudio alias patchouli_original_audio_fixture",shorter);
        const MCIERROR error=mciSendStringW(command,NULL,0,NULL);
        if (error) fprintf(stderr,"MCI original index=%u path_chars=%zu error=%lu\n",i,wcslen(shorter),(unsigned long)error);
        assert(!error);
        assert(!mciSendStringW(L"close patchouli_original_audio_fixture",NULL,0,NULL));
    }
    puts("PASS: supplied original BGM parser/loop/crossfade and all ten active WAV MCI open/close; no playback");
}

int main(void)
{
    wchar_t temporary[AUDIO_PATH_CAP],base[AUDIO_PATH_CAP],first[AUDIO_PATH_CAP],second[AUDIO_PATH_CAP],path[AUDIO_PATH_CAP];
    assert(GetTempPathW(AUDIO_PATH_CAP,temporary));
    char root[AUDIO_PATH_CAP*3];assert(WideCharToMultiByte(CP_UTF8,0,temporary,-1,root,sizeof root,NULL,NULL));
    wchar_t suffix[100];swprintf(suffix,100,L"patchouli-audio-%lu-中文 空格",GetCurrentProcessId());
    assert(audio_path_from_utf8(root,suffix,base,AUDIO_PATH_CAP));assert(CreateDirectoryW(base,NULL));
    wchar_t segment[181];for (unsigned i=0;i<180;++i) segment[i]=L'x';segment[64]=0;
    swprintf(first,AUDIO_PATH_CAP,L"%ls\\%ls",base,segment);assert(CreateDirectoryW(first,NULL));
    segment[64]=L'x';segment[180]=0;
    swprintf(second,AUDIO_PATH_CAP,L"%ls\\%ls",first,segment);assert(CreateDirectoryW(second,NULL));
    swprintf(path,AUDIO_PATH_CAP,L"%ls\\测试 音频.wav",second);assert(wcslen(path)>MAX_PATH);
    unsigned char wave[60]={0};memcpy(wave,"RIFF",4);u32(wave+4,52);memcpy(wave+8,"WAVEfmt ",8);u32(wave+16,16);
    u32(wave+20,0x00020001);u32(wave+24,SAMPLE_RATE);u32(wave+28,SAMPLE_RATE*4);u32(wave+32,0x00100004);
    memcpy(wave+36,"data",4);u32(wave+40,16);for (unsigned i=44;i<60;i+=2) wave[i]=40;
    write_bytes(path,wave,sizeof wave);
    wchar_t mci_path[AUDIO_PATH_CAP];
    wchar_t medium[AUDIO_PATH_CAP];swprintf(medium,AUDIO_PATH_CAP,L"%ls\\测试 音频.wav",first);
    assert(wcslen(medium)>=128 && wcslen(medium)<240);write_bytes(medium,wave,sizeof wave);
    assert(audio_mci_path(medium,mci_path,AUDIO_PATH_CAP) && wcslen(mci_path)<128);
    wchar_t medium_command[AUDIO_PATH_CAP+80];swprintf(medium_command,AUDIO_PATH_CAP+80,L"open \"%ls\" type waveaudio alias patchouli_mci_medium",mci_path);
    assert(!mciSendStringW(medium_command,NULL,0,NULL));assert(!mciSendStringW(L"close patchouli_mci_medium",NULL,0,NULL));
    assert(DeleteFileW(medium));
    if (audio_mci_path(path,mci_path,AUDIO_PATH_CAP)) {
        wchar_t command[AUDIO_PATH_CAP+80];swprintf(command,AUDIO_PATH_CAP+80,L"open \"%ls\" type waveaudio alias patchouli_mci_regression",mci_path);
        assert(!mciSendStringW(command,NULL,0,NULL));assert(!mciSendStringW(L"close patchouli_mci_regression",NULL,0,NULL));
    }
    Track valid=load_track(path);assert(valid.samples && valid.loop_end==4);
    for (unsigned i=0;i<25;++i) assert(track_frame(&valid)[0]==40);
    assert(!load_track(NULL).wave && !load_track(L"").wave && !load_track(L"Z:\\__patchouli_missing__.wav").wave);
    u32(wave+40,0xFFFFFFFF);write_bytes(path,wave,sizeof wave);assert(!load_track(path).wave);
    u32(wave+40,16);u32(wave+28,123);write_bytes(path,wave,sizeof wave);assert(!load_track(path).wave);
    u32(wave+28,SAMPLE_RATE*4);write_bytes(path,wave,20);assert(!load_track(path).wave);
    write_bytes(path,wave,sizeof wave);
    Mix mix={.opening=valid,.final=valid};int16_t *pcm=calloc((FADE_FRAMES+8)*2,sizeof *pcm);assert(pcm);
    render(&mix,pcm,FADE_FRAMES+8,true);assert(mix.playing_final && pcm[2*(FADE_FRAMES+7)]==40);free(pcm);free(valid.wave);
    device_entered=CreateEventW(NULL,TRUE,FALSE,NULL);device_release=CreateEventW(NULL,TRUE,FALSE,NULL);assert(device_entered && device_release);
    assert(music_stream_start(NULL,NULL,false));assert(WaitForSingleObject(worker,2000)==WAIT_OBJECT_0);
#if PATCHOULI_PLAYER
    unsigned error=0,report=music_stream_events(&error);assert(!report && !worker && !active_job);
#else
    unsigned error=0,report=music_stream_events(&error);assert((report&3)==3 && !worker && !active_job);
#endif
    wchar_t *borrowed=_wcsdup(path);assert(borrowed);
    InterlockedExchange(&block_device,1);assert(music_stream_start(borrowed,path,false));
    borrowed[0]=0;free(borrowed); /* caller storage can disappear immediately */
    assert(WaitForSingleObject(device_entered,2000)==WAIT_OBJECT_0);
    const ULONGLONG start=GetTickCount64();music_stream_stop();
    assert(GetTickCount64()-start<250 && worker && active_job); /* fake driver is still blocked */
    assert(music_stream_start(path,path,true) && pending_job);
    assert(pending_job->opening!=path && !wcscmp(pending_job->opening,path));
    assert(pending_job->start_final);
    assert(music_stream_start(path,path,false) && pending_job && !pending_job->start_final);
    music_stream_enter_final();
    assert(pending_job->start_final); /* transition while restart is queued */
    InterlockedExchange(&block_device,0);SetEvent(device_release);
    bool device_error_seen=false;
    for (unsigned i=0;i<400;++i) {
        report=music_stream_events(&error);device_error_seen|=(report&MUSIC_DEVICE_ERROR)!=0;
        if (!worker && !pending_job) break;
        Sleep(5);
    }
#if PATCHOULI_PLAYER
    assert(!worker && !active_job && !pending_job && !device_error_seen && !error && !report);
#else
    assert(!worker && !active_job && !pending_job && device_error_seen && error==MMSYSERR_BADDEVICEID);
#endif
    music_stream_stop();music_stream_events(NULL);
    CloseHandle(device_entered);CloseHandle(device_release);
    assert(DeleteFileW(path));assert(RemoveDirectoryW(second));assert(RemoveDirectoryW(first));assert(RemoveDirectoryW(base));
    supplied_originals();
    puts("PASS: actual WAV parser corruption/truncation; mixer transition/loop; Chinese/spaces/128-239 and >260 UTF-16 paths; real MCI open/close; missing audio; device error; owned paths; nonblocking stop, queued restart replacement and final-stage transition while driver blocked");
    return 0;
}
