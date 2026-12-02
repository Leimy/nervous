work/3:
# i_breakpoint_trampoline
    str x30, [x20, -8]!
    b L126
    bl L47
L126:
# i_test_yield
    adr x2, work/3
    subs w22, w22, 1
    b.le L49
# is_lt_fss
    cmp x26, x25
    b.eq L128
    and x8, x26, x25
    and x8, x8, 15
    cmp x8, 15
    b.ne L127
    cmp x26, x25
    b L128
L127:
    mov x0, x26
    mov x1, x25
    bl L130
L128:
    b.ge @label_32-9
# i_move_sd
    mov x25, x27
# return
    ldr x30, [x20], 8
    subs w22, w22, 1
    b.mi L73
    ret x30
# label_L
@label_32-9:
label_32:
# line_I
# i_plus_jIssd
    mov x2, 31
    adds x0, x25, 16
    and x8, x25, 15
# test for not overflow and small operands
    ccmp x8, 15, 0, 9
    b.eq L132
    mov x1, x25
    str w22, [x21, 112]
    bl L64
    ldr w22, [x21, 112]
L132:
    mov x28, x0
# i_mul_add_jssssd
# (adding zero)
# simplified test for small operands since other types are boxed
    and x8, x25, x25
    tbnz x8, 0, L133
    mov x1, x25
    mov x2, x25
    bl L136
    b L134
L133:
# multiply smalls
    and x10, x25, -16
    asr x11, x25, 4
    mul x0, x10, x11
    smulh x9, x10, x11
    add x0, x0, 15
# test whether the result fits in a small
    asr x10, x0, 63
    cmp x9, x10
    b.eq L134
    bl L138
L134:
    mov x25, x0
# i_rem_jIssd
    mov x2, 127
    and x13, x25, 15
    cmp x13, 15
    b.ne L139
    asr x8, x25, 4
    mov x9, 7
    sdiv x0, x8, x9
    msub x1, x0, x9, x8
    orr x1, x13, x1, 4
    b L140
L139:
    mov x1, x25
    mov x3, 4309084448
    bl L142
L140:
    mov x25, x1
# i_plus_jIssd
    and x8, x25, -16
    adds x0, x27, x8
    and x8, x27, 15
# test for not overflow and small operands
    ccmp x8, 15, 0, 9
    b.eq L143
    mov x1, x27
    mov x2, x25
    str w22, [x21, 112]
    bl L64
    ldr w22, [x21, 112]
L143:
    mov x27, x0
# i_move_sd
    mov x25, x28
# i_call_only_f
    ldr x30, [x20], 8
    b work/3
# i_flush_stubs
