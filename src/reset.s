.syntax unified
.cpu arm7tdmi
.arm
.ifdef REBUILT
.global reset
.endif
reset:
    mov r0, #0x12
    msr cpsr_c, r0
    ldr sp, irq_stack
    mov r0, #0
    ldr r1, flag
    strh r0, [r1]
    mov r0, #0x1f
    msr cpsr_c, r0
    ldr sp, system_stack
    ldr r0, handler
    ldr r1, irq_vector
    str r0, [r1]
    ldr r0, entry
    mov lr, pc
    bx r0
    b reset
irq_stack:    .word 0x03007fa0
system_stack: .word 0x03007f00
irq_vector:   .word 0x03007ffc
flag:         .word 0x03000004
.ifdef REBUILT
handler:      .word dispatch_irq
entry:        .word game_entry
.else
handler:      .word 0x08000138
entry:        .word 0x08000275
.endif
