// int launch_game(ConfigEntry *environment, uint64_t entry): starts a homebrew as hbloader does, and returns when it
// exits, which it does by jumping to the address in x30 with the stack as it was
    .section .text.launch_game, "ax", %progbits
    .global launch_game
    .type launch_game, %function
    .align 2
launch_game:
    stp x29, x30, [sp, #-160]!
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]
    stp x25, x26, [sp, #64]
    stp x27, x28, [sp, #80]
    stp d8, d9, [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    adrp x9, g_launchStack
    mov x10, sp
    str x10, [x9, #:lo12:g_launchStack]
    mov x2, x1
    mov x1, #-1
    adr x30, 1f
    br x2
1:  adrp x9, g_launchStack
    ldr x10, [x9, #:lo12:g_launchStack]
    mov sp, x10
    ldp x19, x20, [sp, #16]
    ldp x21, x22, [sp, #32]
    ldp x23, x24, [sp, #48]
    ldp x25, x26, [sp, #64]
    ldp x27, x28, [sp, #80]
    ldp d8, d9, [sp, #96]
    ldp d10, d11, [sp, #112]
    ldp d12, d13, [sp, #128]
    ldp d14, d15, [sp, #144]
    ldp x29, x30, [sp], #160
    ret

// The kernel hands every crash to the program it started: hbloader, which passes it here, and this to the game, whose
// crash report then works as without the loader
    .section .text.__libnx_exception_entry, "ax", %progbits
    .global __libnx_exception_entry
    .type __libnx_exception_entry, %function
    .align 2
__libnx_exception_entry:
    adrp x7, g_exceptionEntry
    ldr x7, [x7, #:lo12:g_exceptionEntry]
    cbz x7, 1f
    br x7
1:  mov w0, #0xf801 // "not handled"
    svc 0x28

    .section .bss.launch, "aw", %nobits
    .align 3
    .global g_exceptionEntry
g_launchStack: .space 8
g_exceptionEntry: .space 8
