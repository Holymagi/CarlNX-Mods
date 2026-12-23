// One function for each kind of first instruction a hook has to move. Each returns 1 for x0 = 0 and w1 = 0, else 2
    .text
    .macro first name
    .global \name
    .type \name, %function
    .align 3
\name:
    .endm
first t_plain
    mov x9, #1
    add x0, x9, x1
    ret
first t_b
    b 1f
    .rept 40
    nop
    .endr
1:  add x0, x1, #1
    ret
first t_bl
    bl 1f
    ret x10
1:  mov x9, x30
    adr x10, 2f
    ret x9
2:  add x0, x1, #1
    b restore
first t_cbz
    cbz x1, 1f
    mov x0, #2
    ret
1:  mov x0, #1
    ret
first t_cbnz
    cbnz w1, 1f
    mov x0, #1
    ret
1:  mov x0, #2
    ret
first t_tbz
    tbz w1, #0, 1f
    mov x0, #2
    ret
1:  mov x0, #1
    ret
first t_bcond
    b.eq 1f
    mov x0, #2
    ret
1:  mov x0, #1
    ret
first t_adr
    adr x9, one
    ldr w9, [x9]
    add w0, w9, w1
    ret
first t_adrp
    adrp x9, one
    ldr w9, [x9, #:lo12:one]
    add w0, w9, w1
    ret
first t_ldr_x
    ldr x9, one
    add w0, w9, w1
    ret
first t_ldr_w
    ldr w9, one
    add w0, w9, w1
    ret
first t_ldrsw
    ldrsw x9, one
    add x0, x9, x1
    ret
first t_ldr_s
    ldr s0, one
    fmov w9, s0
    add w0, w9, w1
    ret
first t_ldr_d
    ldr d0, one
    fmov x9, d0
    add w0, w9, w1
    ret
first t_ldr_q
    ldr q0, one
    fmov x9, d0
    add w0, w9, w1
    ret
    .align 4
one: .quad 1, 0
// int call(f, x1): with the flags set from x1, and x30 kept for t_bl, which changes it
    .global call
call:
    stp x29, x30, [sp, #-16]!
    mov x9, x0
    mov x0, #0
    cmp x1, #0
    blr x9
restore:
    ldp x29, x30, [sp], #16
    ret

    .global detour
detour:
    adrp x9, s_calls
    ldr w10, [x9, #:lo12:s_calls]
    add w10, w10, #1
    str w10, [x9, #:lo12:s_calls]
    adrp x9, s_original
    ldr x9, [x9, #:lo12:s_original]
    br x9
