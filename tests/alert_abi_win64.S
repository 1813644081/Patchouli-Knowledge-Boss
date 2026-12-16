/* Synthetic SDK caller. All values belong to this standalone fixture. */
.text
.globl pw_test_through_slot
.def pw_test_through_slot; .scl 2; .type 32; .endef
.seh_proc pw_test_through_slot
pw_test_through_slot:
    pushq %r13
    .seh_pushreg %r13
    subq $0x20,%rsp
    .seh_stackalloc 0x20
    .seh_endprologue
    movq %rcx,%r13
    leaq .Ltest_return(%rip),%rax
    testl %edx,%edx
    jnz .Ltest_matched
    incq %rax
.Ltest_matched:
    movq %rax,pw_alert_return_pc(%rip)
    movl $0x7abc1357,%eax
    movd %eax,%xmm0
    movd %eax,%xmm1
    movd %eax,%xmm2
    movd %eax,%xmm3
    movd %eax,%xmm4
    movd %eax,%xmm5
    movl $0x4552,%ecx
    movl $0x7834,%edx
    movl $8,%r8d
    movl $9,%r9d
    movl $10,%r10d
    movl $11,%r11d
    call pw_alert_player_slot
.Ltest_return:
    movd %xmm1,%ecx
    cmpl $0x7abc1357,%ecx
    je .Ltest_back
    xorl %eax,%eax
.Ltest_back:
    addq $0x20,%rsp
    popq %r13
    retq
.seh_endproc

.globl pw_test_player_slot_next
.def pw_test_player_slot_next; .scl 2; .type 32; .endef
pw_test_player_slot_next:
    incl pw_test_next_calls(%rip)
    cmpl $0x7abc1357,%eax
    jne .Lbad
    cmpl $0x4552,%ecx
    jne .Lbad
    cmpl $0x7834,%edx
    jne .Lbad
    cmpl $8,%r8d
    jne .Lbad
    cmpl $9,%r9d
    jne .Lbad
    cmpl $10,%r10d
    jne .Lbad
    cmpl $11,%r11d
    jne .Lbad
    movd %xmm0,%ecx
    cmpl %eax,%ecx
    jne .Lbad
    movd %xmm1,%ecx
    cmpl %eax,%ecx
    jne .Lbad
    movd %xmm2,%ecx
    cmpl %eax,%ecx
    jne .Lbad
    movd %xmm3,%ecx
    cmpl %eax,%ecx
    jne .Lbad
    movd %xmm4,%ecx
    cmpl %eax,%ecx
    jne .Lbad
    movd %xmm5,%ecx
    cmpl %eax,%ecx
    jne .Lbad
    movl $3,%eax
    retq
.Lbad:
    xorl %eax,%eax
    retq
