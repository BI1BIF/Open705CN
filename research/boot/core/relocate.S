.syntax unified
.cpu cortex-a9
.arm
.text
.global enter_copy
.type enter_copy,%function
enter_copy:
    cpsid aif,#0x13
    dsb
    mrc p15,0,r3,c1,c0,0
    bic r3,r3,#0x1800
    bic r3,r3,#5
    mcr p15,0,r3,c1,c0,0
    isb
    mov r3,#0
    mcr p15,0,r3,c7,c5,0
    mcr p15,0,r3,c7,c5,6
    dsb
    isb
    ldr r2,=0x20004000
    bx r2
    .ltorg
.balign 4
.global copy_begin,copy_end
copy_begin:
    /* Position independent, uses no stack, never touches the wake byte at 0x20004F20. */
    movw r4,#0x5000
    movt r4,#0x2000
    mov r5,r4
1:  ldr r2,[r0],#4
    str r2,[r4],#4
    subs r1,r1,#4
    bne 1b
    mov r3,#0
    dsb
    mcr p15,0,r3,c7,c5,0
    mcr p15,0,r3,c7,c5,6
    mcr p15,0,r5,c12,c0,0
    dsb
    isb
    movw sp,#0xb000
    movt sp,#0x2084
    mov r0,r5
    mov r1,#0
    mov r2,#0
    bx r5
copy_end:
.global wake_begin,wake_end
wake_begin:
    ldr r0, wake_location
    ldrb r0,[r0]
    bx lr
    ldr r1, wake_location
    strb r0,[r1]
    bx lr
wake_location:
    .word 0x20004f20
wake_end:
