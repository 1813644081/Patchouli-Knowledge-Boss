enum { AUDIO_PATH_CAP=32768 };
/* Windows extended-length UTF-16 path. UTF-8 mod folders may contain Chinese,
 * spaces or be deeper than MAX_PATH; no machine-specific drive is embedded. */
static bool audio_path_from_utf8(const char *folder,const wchar_t *suffix,wchar_t *out,size_t capacity)
{
    if (!out || !capacity) return false;
    out[0]=0;if (!folder || !*folder || !suffix) return false;
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,folder,-1,NULL,0);
    if (count<=0 || count>=AUDIO_PATH_CAP) return false;
    wchar_t *wide=calloc((size_t)count,sizeof *wide),*absolute=calloc(AUDIO_PATH_CAP,sizeof *absolute);
    if (!wide || !absolute) {free(wide);free(absolute);return false;}
    bool okay=false;
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,folder,-1,wide,count)) goto done;
    DWORD size=GetFullPathNameW(wide,AUDIO_PATH_CAP,absolute,NULL);
    if (!size || size>=AUDIO_PATH_CAP) goto done;
    while (size && (absolute[size-1]==L'\\' || absolute[size-1]==L'/')) absolute[--size]=0;
    const wchar_t *prefix=L"\\\\?\\",*base=absolute;
    if (!wcsncmp(base,L"\\\\?\\",4)) prefix=L"";
    else if (!wcsncmp(base,L"\\\\",2)) {prefix=L"\\\\?\\UNC\\";base+=2;}
    if (wcslen(prefix)+wcslen(base)+wcslen(suffix)+2u>capacity) goto done;
    okay=swprintf(out,capacity,L"%ls%ls\\%ls",prefix,base,suffix)>=0;
done:
    free(wide);free(absolute);if (!okay) out[0]=0;return okay;
}
static bool audio_mci_path(const wchar_t *path,wchar_t *out,size_t capacity)
{
    if (!path || !out || !capacity) return false;
    out[0]=0;
    if (wcslen(path)<128u && wcslen(path)<capacity) {wcscpy(out,path);return true;}
    /* Current waveaudio rejects a 133-character existing filename (MCI 304),
     * while its 89-character NTFS alias opens. The previous 240 threshold
     * missed ordinary deep mod folders. Keep below the legacy 128 buffer;
     * never truncate the filename or create a substitute audio file. */
    if (capacity>UINT32_MAX) return false;
    const DWORD size=GetShortPathNameW(path,out,(DWORD)capacity);
    if (!size || size>=capacity || size>=128u) {out[0]=0;return false;}
    return true;
}
