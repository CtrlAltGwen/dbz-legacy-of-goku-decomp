@ 0800e8d8  BL saves the return address in LR. BX selects ARM or Thumb.
.cpu arm7tdmi
.thumb
.text
.irp n,0,1,2,3,4,5,6,7
.thumb_func
call_r\n:
    bx r\n
.endr

@ 0800f358  ARM veneers for Thumb handlers.
.arm
.irp handler,0x0800ed25,0x0800ee25
    ldr ip, [pc]
    bx ip
    .word \handler
.endr
