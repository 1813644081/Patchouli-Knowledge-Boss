/* Windows x64 only, Build 25480438. Typed SDK PlayerSlot detour.
 * The HUD caller keeps its root in nonvolatile r13 and a live float in
 * xmm1. A normal C detour is allowed to destroy that float. Preserve all
 * volatile argument/scratch registers around our only extra call and then
 * tail-transfer to the SDK's next function with the original caller frame.
 * Other callers and inactive frames never enter C. */
.text
.p2align 4
.globl pw_alert_player_slot
.def pw_alert_player_slot; .scl 2; .type 32; .endef
.seh_proc pw_alert_player_slot
pw_alert_player_slot:
    subq $0xb8, %rsp
    .seh_stackalloc 0xb8
    .seh_endprologue
    cmpq $0, pw_alert_until(%rip)
    jne .Lpw_slot_check
    cmpq $0, phase_title_frame(%rip)
    je .Lpw_slot_next
.Lpw_slot_check:
    movq %rax, 0xb0(%rsp)
    movq 0xb8(%rsp), %rax
    cmpq pw_alert_return_pc(%rip), %rax
    jne .Lpw_slot_other
    movq %rcx, 0x20(%rsp)
    movq %rdx, 0x28(%rsp)
    movq %r8,  0x30(%rsp)
    movq %r9,  0x38(%rsp)
    movq %r10, 0x40(%rsp)
    movq %r11, 0x48(%rsp)
    movdqu %xmm0, 0x50(%rsp)
    movdqu %xmm1, 0x60(%rsp)
    movdqu %xmm2, 0x70(%rsp)
    movdqu %xmm3, 0x80(%rsp)
    movdqu %xmm4, 0x90(%rsp)
    movdqu %xmm5, 0xa0(%rsp)
    movq %r13, %rcx
    call pw_alert_submit
    movdqu 0x50(%rsp), %xmm0
    movdqu 0x60(%rsp), %xmm1
    movdqu 0x70(%rsp), %xmm2
    movdqu 0x80(%rsp), %xmm3
    movdqu 0x90(%rsp), %xmm4
    movdqu 0xa0(%rsp), %xmm5
    movq 0x20(%rsp), %rcx
    movq 0x28(%rsp), %rdx
    movq 0x30(%rsp), %r8
    movq 0x38(%rsp), %r9
    movq 0x40(%rsp), %r10
    movq 0x48(%rsp), %r11
.Lpw_slot_other:
    movq 0xb0(%rsp), %rax
.Lpw_slot_next:
    addq $0xb8, %rsp
    jmpq *pw_alert_slot_next(%rip)
.seh_endproc
