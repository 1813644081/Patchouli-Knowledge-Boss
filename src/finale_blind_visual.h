/* The finale's two-second visual blindness is owned by this mod. It does not
 * change native Blind's shared row or clear another source's status. */
static SRWLOCK finale_blind_lock=SRWLOCK_INIT;
static struct {ULONGLONG start,end;uint32_t avatar;} finale_blind_visual;
static void clear_finale_blind_visual(void)
{
    AcquireSRWLockExclusive(&finale_blind_lock);memset(&finale_blind_visual,0,sizeof finale_blind_visual);
    ReleaseSRWLockExclusive(&finale_blind_lock);
}
static bool finale_blind_visible(void)
{
    AcquireSRWLockShared(&finale_blind_lock);
    const bool active=finale_blind_visual.avatar && GetTickCount64()<finale_blind_visual.end;
    ReleaseSRWLockShared(&finale_blind_lock);return active;
}
static float finale_blind_opacity(ULONGLONG now,ULONGLONG start,ULONGLONG end)
{
    if (now<start || now>=end || end<=start) return 0;
    const float remaining=(float)(end-now),elapsed=(float)(now-start);
    return .96f*fminf(1,fminf(elapsed/80,remaining/450));
}
static void draw_finale_blind(const HfDraw *draw)
{
    ULONGLONG start,end;
    AcquireSRWLockShared(&finale_blind_lock);start=finale_blind_visual.start;end=finale_blind_visual.end;
    ReleaseSRWLockShared(&finale_blind_lock);
    const float alpha=finale_blind_opacity(GetTickCount64(),start,end);
    if (alpha>0 && draw && draw->rect) draw->rect(0,0,draw->width,draw->height,HF_RGBA(245,249,255,(uint32_t)lroundf(255*alpha)),0,0);
}
