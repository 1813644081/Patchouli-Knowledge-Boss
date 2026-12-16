#pragma once
#include "proximity_events.h"

/* One typed SDK hook, guarded for the exact HUD caller. Never keep a
 * pointer into the native HUD across calls. Keep the SDK next pointer in
 * the exported-scope variable itself, as it can change during chaining. */
_Static_assert(sizeof(void *)==8, "HUD hook requires Windows x64");
HfFn_PlayerSlot pw_alert_slot_next;
uintptr_t pw_alert_return_pc;
_Alignas(8) volatile LONG64 pw_alert_until;
extern uint32_t pw_alert_player_slot(void *players,uint32_t player);
static bool pw_alert_installed,pw_alert_refused;
static ULONGLONG pw_alert_next_check;
static PwAlertState pw_alert_state;
static ULONGLONG pw_next_alert_sample;

static void pw_reset_alert(void)
{
    InterlockedExchange64(&pw_alert_until,0);
    pw_alert_state=(PwAlertState){0};
    pw_next_alert_sample=0;
}

/* All game state checks are on the game tick. This call runs only at
 * the native transient-candidate collection site, before stock merge. */
void pw_alert_submit(void *hud)
{
    const uintptr_t base=(uintptr_t)hud;
    const LONG64 expiry=InterlockedCompareExchange64(&pw_alert_until,0,0);
    if (expiry<=0 || GetTickCount64()>=(ULONGLONG)expiry ||
        !base || base%_Alignof(PwHudFrame) ||
        base>UINTPTR_MAX-PW_FRAME_OFFSET-sizeof(PwHudFrame)) return;
    PwHudFrame *frame=(PwHudFrame *)(base+PW_FRAME_OFFSET);
    if (writable_record(frame,sizeof *frame))
        (void)pw_alert_append(frame,&pw_alert_events[PW_NEAR_PATCHOULI]);
}

enum { PW_SLOT_RVA=0x606820u, PW_SLOT_RETURN=0x183e12fu };
static const struct {uint32_t rva; const char *pattern;} pw_hud_contract[]={
    {0x606820u,"48 83 EC 08 3B 15 F6 D3 E7 02 4C 8B D1 75 18 B8"},
    {0x183d98fu,"4C 8B E9 48 89 75 C8 41 8B FC 44 39 A0 C0 02 00 00 74"},
    {0x183dcb3u,"45 89 A5 C0 66 01 00 44 39 63 0C 0F 86 00 01 00 00"},
    {0x183e112u,"41 8B D7 48 6B C1 34 48 8B 0D 48 83 AE 01 F3 42 0F 10 8C 18 C0 00 00 00 E8 F1 86 DC FE 83 F8 04 73 27"},
    {0x183e15du,"41 0F 2F CD 76 50 84 C0 75 4C 41 8B 85 C0 66 01 00 0F 28 05 8B C4 B8 00 48 6B C8 2C F3 42 0F 11"},
    {0x183e431u,"0F 28 05 18 AF B8 00 8B CA 48 6B D1 2C 46 89 A4 2A 00 64 01 00 42 89 84 2A 04 64 01 00 42 0F 11 84 2A 08"},
    {0x183e46eu,"41 8B 85 C0 66 01 00 41 8B DC 85 C0 0F 84 6D 01 00 00 45 8B 85 84 69 01 00"},
    {0x183e4b0u,"8B C2 48 6B C8 2C 46 3B 8C 29 C8 66 01 00 74 09 FF C2 41 3B"},
    {0x183e4e2u,"48 6B C8 2C 46 3B 94 29 C4 66 01 00 77 0A FF C2"},
    {0x183ea00u,"83 FB 02 0F 83 A2 00 00 00 44 8B F3 49 69 CE 98 0C 00 00 49 6B F6 2C"},
    {0x183ea5du,"42 8B 94 2E C8 66 01 00 0F 29 45 10 E8 A2 D3 02 00"}
};

static bool pw_install_alert(void)
{
    if (pw_alert_installed) return true;
    if (pw_alert_refused) return false;
    if (!api->module_base || !api->code_matches || !api->resource_hash ||
        !api->function || !api->hook_function ||
        (((uint32_t)(api->resource_hash(PW_BRIEFING_NAME "#text")>>32))^4u)!=PW_NEAR_TEXT_ID) return false;
    size_t size=0;
    const uintptr_t game=api->module_base("game.dll",&size);
    if (!game || size>UINTPTR_MAX-game || size<0x183eaa0u ||
        (uintptr_t)hf_fn_PlayerSlot(owner)!=game+PW_SLOT_RVA) return false;
    for (size_t i=0;i<sizeof pw_hud_contract/sizeof pw_hud_contract[0];++i)
        if (!api->code_matches(game+pw_hud_contract[i].rva,pw_hud_contract[i].pattern)) return false;
    pw_alert_return_pc=game+PW_SLOT_RETURN;
    if (hf_hook_PlayerSlot(owner,pw_alert_player_slot,&pw_alert_slot_next,0)) {
        pw_alert_return_pc=0;
        pw_alert_refused=true; /* A loader refusal is final for this session. */
        return false;
    }
    pw_alert_installed=true;
    return true;
}

/* Function mappings and HUD code may become available after the core
 * encounter. Only repeat the read-only preflight. A queued SDK request,
 * successful link or explicit refusal always stops registration attempts. */
static void pw_poll_alert_binding(ULONGLONG now)
{
    if (pw_alert_installed || pw_alert_refused || now<pw_alert_next_check) return;
    pw_alert_next_check=now+1000u;
    (void)pw_install_alert();
}
