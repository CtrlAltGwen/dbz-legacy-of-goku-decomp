@ The BIOS calls the dispatcher copied to 03003bbc by init_interrupts.
.syntax unified
.cpu arm7tdmi
.arm

@ 08000118  CPSR interrupt mask.
enable_irq:
    mrs r0, cpsr
    bic r0, r0, #0x80
    msr cpsr_c, r0
    bx lr
disable_irq:
    mrs r0, cpsr
    orr r0, r0, #0x80
    msr cpsr_c, r0
    bx lr

@ 08000138  Serve DMA2 first in IRQ mode, then dispatch one source at a time in system mode.
.global dispatch_irq
dispatch_irq:
    mov r3, #64, 12             @ 0x04000000
    ldr r2, [r3, #0x200]!
    ldrh r1, [r3, #8]
    mrs r0, spsr
    push {r0, r1, r2, r3, r4, r5, lr}
    mov r0, #1
    strh r0, [r3, #8]
    and r1, r2, r2, lsr #16
    mov r12, #0x9f
    mov r4, #40
    ands r0, r1, #64, 28        @ 0x400
    bne acknowledge
    mov r12, #0x1f
    mov r4, #0
    ands r0, r1, #1
    bne found
    mov r4, #4
    ands r0, r1, #2
    bne found
    mov r4, #8
    ands r0, r1, #4
    bne found
    mov r4, #12
    ands r0, r1, #8
    bne found
    mov r4, #16
    ands r0, r1, #0x10
    bne found
    mov r4, #20
    ands r0, r1, #0x20
    bne found
    mov r4, #24
    ands r0, r1, #0x40
    bne found
    mov r4, #28
    ands r0, r1, #0x80
    bne found
    mov r4, #32
    ands r0, r1, #64, 30        @ 0x100
    bne found
    mov r4, #36
    ands r0, r1, #128, 30       @ 0x200
    bne found
    mov r4, #44
    ands r0, r1, #128, 28       @ 0x800
    bne found
    mov r4, #48
    ands r0, r1, #64, 26        @ 0x1000
    bne found
    ands r0, r1, #128, 26       @ 0x2000
    beq restore
removed:
    b removed
found:
    bic r2, r2, r0
acknowledge:
    strh r0, [r3, #2]
    strh r2, [r3]
    ldr r1, pending
    ldrh r3, [r1]
    orr r3, r3, r0
    strh r3, [r1]
    mrs r5, cpsr
    bic r0, r5, #0x80
    orr r0, r0, r12
    msr cpsr_c, r0
    push {r6, lr}
    add lr, pc, #41             @ thumb_return + 1
    add r6, pc, #8              @ resume
    ldr r1, handlers
    ldr r0, [r1, r4]
    bx r0
resume:
    pop {r6, lr}
    msr cpsr_fsxc, r5
restore:
    pop {r0, r1, r2, r3, r4, r5, lr}
    strh r2, [r3]
    strh r1, [r3, #8]
    msr spsr_fsxc, r0
    bx lr
.thumb
thumb_return:
    bx r6
    .hword 0
.arm
pending:  .word 0x03003b82
handlers: .word 0x03003b84
