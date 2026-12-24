@ ARM mixer routines copied to IWRAM by init_audio.
.syntax unified
.cpu arm7tdmi
.arm

@ 080089ec  Single-sided mixing splits the 18.14 position into address and fraction.
    .global mix_side
mix_side:
    push {r4, r5, r6, r7}
    ldrb r3, [r0, #15]
    add r1, r1, r3, lsl #2
    ldrb r3, [r0, #14]
    ldm r0, {r4, r5, r7}
    lsl r6, r4, #18
    add r4, r7, r4, asr #14
    lsl r7, r5, #18
    asr r5, r5, #14
    rsb r0, r2, #0
    and r0, r0, #3
    add r0, r0, r0, lsl #1
    add pc, pc, r0, lsl #3
    nop
side_four:
    ldrsb r12, [r4]
    ldr r0, [r1]
    mla r0, r12, r3, r0
    adds r6, r6, r7
    adc r4, r4, r5
    str r0, [r1], #8
    ldrsb r12, [r4]
    ldr r0, [r1]
    mla r0, r12, r3, r0
    adds r6, r6, r7
    adc r4, r4, r5
    str r0, [r1], #8
    ldrsb r12, [r4]
    ldr r0, [r1]
    mla r0, r12, r3, r0
    adds r6, r6, r7
    adc r4, r4, r5
    str r0, [r1], #8
    ldrsb r12, [r4]
    ldr r0, [r1]
    mla r0, r12, r3, r0
    adds r6, r6, r7
    adc r4, r4, r5
    str r0, [r1], #8
    subs r2, r2, #4
    bhi side_four
    pop {r4, r5, r6, r7}
    bx lr

@ 08008a94  Equal volume on both sides. Handle the tail before groups of four.
    .global mix_center
mix_center:
    push {r4, r5, r6, r7, r8, r9, r10, r11}
    ldrb r7, [r0, #14]
    ldm r0, {r3, r4, r8}
    lsl r5, r3, #18
    lsl r6, r4, #18
    add r3, r8, r3, asr #14
    asr r4, r4, #14
    tst r2, #1
    beq center_odd_done
    ldrsb r8, [r3]
    ldm r1, {r0, r12}
    mul r9, r8, r7
    add r0, r0, r9
    add r12, r12, r9
    stmia r1!, {r0, r12}
    adds r5, r5, r6
    adc r3, r3, r4
    subs r2, r2, #1
    beq center_done
center_odd_done:
    tst r2, #2
    bne center_two
center_four:
    ldm r1, {r0, r10, r11, r12}
    ldrsb r8, [r3]
    mul r9, r8, r7
    add r0, r0, r9
    add r10, r10, r9
    adds r5, r5, r6
    adc r3, r3, r4
    ldrsb r8, [r3]
    mul r9, r8, r7
    add r11, r11, r9
    add r12, r12, r9
    adds r5, r5, r6
    adc r3, r3, r4
    stmia r1!, {r0, r10, r11, r12}
center_two:
    ldm r1, {r0, r10, r11, r12}
    ldrsb r8, [r3]
    mul r9, r8, r7
    add r0, r0, r9
    add r10, r10, r9
    adds r5, r5, r6
    adc r3, r3, r4
    ldrsb r8, [r3]
    mul r9, r8, r7
    add r11, r11, r9
    add r12, r12, r9
    adds r5, r5, r6
    adc r3, r3, r4
    stmia r1!, {r0, r10, r11, r12}
    subs r2, r2, #4
    bhi center_four
center_done:
    pop {r4, r5, r6, r7, r8, r9, r10, r11}
    bx lr

@ 08008b68  Independent left and right volumes at +14 and +15.
    .global mix_stereo
mix_stereo:
    push {r4, r5, r6, r7, r8, r9, r10, r11}
    ldrb r7, [r0, #14]
    ldrb r8, [r0, #15]
    ldm r0, {r3, r4, r9}
    lsl r5, r3, #18
    lsl r6, r4, #18
    add r3, r9, r3, asr #14
    asr r4, r4, #14
    tst r2, #1
    beq stereo_odd_done
    ldrsb r9, [r3]
    ldm r1, {r0, r12}
    mla r0, r9, r7, r0
    mla r12, r9, r8, r12
    adds r5, r5, r6
    adc r3, r3, r4
    stmia r1!, {r0, r12}
    subs r2, r2, #1
    beq stereo_done
stereo_odd_done:
    tst r2, #2
    bne stereo_two
stereo_four:
    ldm r1, {r0, r10, r11, r12}
    ldrsb r9, [r3]
    mla r0, r9, r7, r0
    mla r10, r9, r8, r10
    adds r5, r5, r6
    adc r3, r3, r4
    ldrsb r9, [r3]
    mla r11, r9, r7, r11
    mla r12, r9, r8, r12
    adds r5, r5, r6
    adc r3, r3, r4
    stmia r1!, {r0, r10, r11, r12}
stereo_two:
    ldm r1, {r0, r10, r11, r12}
    ldrsb r9, [r3]
    mla r0, r9, r7, r0
    mla r10, r9, r8, r10
    adds r5, r5, r6
    adc r3, r3, r4
    ldrsb r9, [r3]
    mla r11, r9, r7, r11
    mla r12, r9, r8, r12
    adds r5, r5, r6
    adc r3, r3, r4
    stmia r1!, {r0, r10, r11, r12}
    subs r2, r2, #4
    bhi stereo_four
stereo_done:
    pop {r4, r5, r6, r7, r8, r9, r10, r11}
    bx lr

@ 08008c2c  Divide by 64, clamp to signed bytes and clear the accumulator.
    .global clip_output
clip_output:
    push {r4, r5, r6, r7, r8, r9, r10, r11}
    mov r8, #0
    mov r9, #0
    mov r10, #0
    mov r11, #0
clip_four:
    ldm r2, {r4, r5, r6, r7}
    stmia r2!, {r8, r9, r10, r11}
    asr r4, r4, #6
    asr r5, r5, #6
    asr r6, r6, #6
    asr r7, r7, #6
    cmp r4, #127
    movgt r4, #127
    cmn r4, #128
    mvnlt r4, #127
    cmp r5, #127
    movgt r5, #127
    cmn r5, #128
    mvnlt r5, #127
    cmp r6, #127
    movgt r6, #127
    cmn r6, #128
    mvnlt r6, #127
    cmp r7, #127
    movgt r7, #127
    cmn r7, #128
    mvnlt r7, #127
    and r4, r4, #255
    orr r4, r4, r6, lsl #8
    and r5, r5, #255
    orr r5, r5, r7, lsl #8
    strh r4, [r0], #2
    strh r5, [r1], #2
    subs r3, r3, #2
    bgt clip_four
    pop {r4, r5, r6, r7, r8, r9, r10, r11}
    bx lr

.thumb
@ 08008cc0  Silent channel.
    .global mix_silent
    .thumb_func
mix_silent:
    bx lr

@ 08008cc2  DMA2 interrupts every 16 bytes.
    .global dma2_interrupt
    .thumb_func
dma2_interrupt:
    ldr r3, played
    ldr r0, [r3]
    adds r0, #16
    str r0, [r3]
    lsls r1, r0, #23
    bne check_ahead
    lsls r2, r0, #22
    bpl restart_left
    ldr r2, dma2
    str r1, [r2, #8]
    ldr r1, right_buffer
    ldr r3, fifo_b
    b restart
restart_left:
    str r1, [r3]
    ldr r2, dma1
    str r1, [r2, #8]
    ldr r1, left_buffer
    ldr r3, fifo_a
restart:
    stmia r2!, {r1, r3}
    ldr r3, dma_control
    str r3, [r2]
check_ahead:
    ldr r1, mixed
    ldr r1, [r1]
    subs r1, r1, r0
    lsls r1, r1, #22
    lsrs r1, r1, #22
    cmp r1, #128
    beq refill
done:
    bx r6
refill:
    ldr r0, busy
    ldrb r0, [r0]
    cmp r0, #0
    bne done
    ldr r0, trampoline
    ldr r1, frame
    bx r0
    .hword 0                    @ Alignment
.arm
@ 08008d0c  Re-enable interrupts before jumping to r1.
enable_and_jump:
    mrs r0, cpsr
    bic r0, r0, #0x80
    msr cpsr_c, r0
    bx r1
played:       .word 0x03003d30
dma2:         .word 0x040000c8
right_buffer: .word 0x0203fc00
fifo_b:       .word 0x040000a4
dma1:         .word 0x040000bc
left_buffer:  .word 0x0203f800
fifo_a:       .word 0x040000a0
dma_control:  .word 0xf6400004   @ Repeat four words per FIFO request with IRQ
mixed:        .word 0x03003d34
busy:         .word 0x03003d3c
trampoline:   .word enable_and_jump
frame:        .word mix_frame
