@ The heap limit depends on SP after saving registers.
.cpu arm7tdmi
.text
.macro enter_arm name
    .thumb
    .thumb_func
    .global \name
\name:
    bx pc
    .hword 0
    .arm
.endm

@ 0800ec48
enter_arm heap_context
context_arm:
    ldr r0, state
    bx lr
state:
    .word 0x03004b20
.thumb
    bx lr
    bx lr

.org 0xee10 - 0xec48
enter_arm reserve_memory
    push {r4, lr}
    bl reserve_arm
    pop {r4, lr}
    bx lr

.org 0xee24 - 0xec48
.thumb
.thumb_func
.global runtime_exit
runtime_exit:
    push {r3, lr}
    ldr r1, exit_reason
    mov r0, #24
    svc 0xab
1:  b 1b
    .hword 0
exit_reason:
    .word 0x20026

.org 0xef90 - 0xec48
enter_arm setup_runtime_stack
    mov r5, lr
    bl context_arm
    mov lr, r5
    mov r4, r0
    mov r1, sp
    mov r3, r10
    bic r0, r0, #7
    add sp, r0, #96
    push {r4, lr}
    bl heap_info_arm
    pop {r4, lr}
    bic sp, r1, #7
    mov r6, #0
    mov r7, #0
    mov r8, #0
    mov r11, #0
    mov ip, r4
    .rept 4
    stmia ip!, {r6, r7, r8, r11}
    .endr
    push {r0, r1, r4, lr}
    mov r0, #0
    mov r1, #0
    bl 1f
1:  add r1, r1, #64
    add r2, r0, r1
    add r2, r2, #68, 30
    str r2, [r4, #28]
    str r1, [r4, #24]
    mov r0, #1
    str r0, [r4, #16]
    pop {r0, r1, r4, lr}
    str r0, [r4, #20]
    mov r1, r0
    mov pc, lr

.org 0xf024 - 0xec48
enter_arm reserve_direct
reserve_arm:
    push {r4, lr}
    push {r0, r1}
    bl context_arm
    mov r4, r0
    pop {r0, r1}
    ldr r3, [r4, #28]
    sub r3, sp, r3
    ldr r2, [r4, #20]
    str r2, [r1]
    add lr, r2, r0
    cmp lr, r3
    bhi refused

    @ Limit the reserve to half the free space or an extra 4 KiB.
    adds r3, r3, lr
    rrx r3, r3
    bic r3, r3, #7
    add r1, lr, #64, 26
    add r1, r1, #7
    bic r1, r1, #7
    cmp r1, r3
    movhi r1, r3
    sub r0, r1, r2
    str r1, [r4, #20]
    pop {r4, lr}
    bx lr
refused:
    mov r2, r0
    mov r0, #0
    bl 1f
1:  pop {r4, lr}
    bx lr

enter_arm heap_noop
    bx lr

@ 0800f0a4  Read heap and stack parameters via semihosting.
enter_arm heap_info
heap_info_arm:
    stmfd sp!, {lr}
    sub sp, sp, #20
    mov r1, sp
    add r2, sp, #4
    str r2, [r1]
    mov r0, #22
    svc 0x123456
    ldr r0, [sp, #4]
    ldr r1, [sp, #12]
    ldr r2, [sp, #8]
    ldr r3, [sp, #16]
    cmp r0, #0
    ldreq r0, fallback
    add sp, sp, #20
    ldmfd sp!, {lr}
    bx lr
    .word -75
fallback:
    .word 0x03004ce0

.thumb
.thumb_func
.global runtime_putchar
runtime_putchar:
    push {r3, lr}
    add r3, sp, #0
    strb r0, [r3]
    mov r0, #3
    mov r1, sp
    svc 0xab
    add sp, #4
    pop {r3}
    bx r3
    .hword 0
