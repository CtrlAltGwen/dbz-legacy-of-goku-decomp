.syntax unified
.cpu arm7tdmi
.thumb
.balign 4
.thumb_func
game_entry:
    push {r4,lr}
    sub sp,#8
    add r0,sp,#4
    bl (game_entry + (init_992c - 0x08000274))
    ldr r4,options
    adds r0,r4,#0
    bl (game_entry + (load_options - 0x08000274))
    ldr r0,block
    bl (game_entry + (init_block - 0x08000274))
    ldrb r0,[r4,#2]
    bl (game_entry + (group_a - 0x08000274))
    ldrb r0,[r4,#3]
    bl (game_entry + (group_b - 0x08000274))
    ldr r0,context
    bl (game_entry + (init_99cc - 0x08000274))
    bl (game_entry + (run_99ee - 0x08000274))
    add sp,#8
    pop {r4,pc}
    .short 0
options: .word 0x03000020
block:   .word 0x03000028
context: .word 0x03004b04
init_992c = 0x0800992d - 1
load_options = 0x0800072f - 1
init_block = 0x080007b5 - 1
group_a = 0x0800ac79 - 1
group_b = 0x0800ac4f - 1
init_99cc = 0x080099cd - 1
run_99ee = 0x080099ef - 1
