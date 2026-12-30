/* ARMv7-A register-only compression rounds for the project's SHA-256.
 * Same FIPS 180-4 recurrence, schedule and constants as core/sha256.c.
 * r0 points to the chaining state, r1 to W[64], r2 to K[64].
 * Run eight rounds per loop, rotating register names instead of copying.
 * AAPCS32, no VFP, no external data. */
.syntax unified
.cpu cortex-a9
.arm
.text
.global sha38_rounds
.type sha38_rounds,%function
.macro round a,b,c,d,e,f,g,h
    ldr r8,[r12],#4
    ldr r9,[lr],#4
    eor r10,\f,\g
    add \h,\h,r8
    and r10,r10,\e
    add \h,\h,r9
    eor r10,r10,\g
    eor r8,\e,\e,ror #5
    add \h,\h,r10
    eor r8,r8,\e,ror #19
    eor r9,\a,\b
    add \h,\h,r8,ror #6
    and r8,\a,\b
    and r9,r9,\c
    add \d,\d,\h
    eor r9,r9,r8
    eor r8,\a,\a,ror #11
    add \h,\h,r9
    eor r8,r8,\a,ror #20
    add \h,\h,r8,ror #2
.endm
sha38_rounds:
    push {r0,r4-r11,lr}
    mov r12,r1
    mov lr,r2
    mov r11,#8
    ldm r0,{r0-r7}
1:
    round r0,r1,r2,r3,r4,r5,r6,r7
    round r7,r0,r1,r2,r3,r4,r5,r6
    round r6,r7,r0,r1,r2,r3,r4,r5
    round r5,r6,r7,r0,r1,r2,r3,r4
    round r4,r5,r6,r7,r0,r1,r2,r3
    round r3,r4,r5,r6,r7,r0,r1,r2
    round r2,r3,r4,r5,r6,r7,r0,r1
    round r1,r2,r3,r4,r5,r6,r7,r0
    subs r11,r11,#1
    bne 1b
    ldr r12,[sp]
    ldm r12,{r8-r11}
    add r0,r0,r8
    add r1,r1,r9
    add r2,r2,r10
    add r3,r3,r11
    stm r12!,{r0-r3}
    ldm r12,{r8-r11}
    add r4,r4,r8
    add r5,r5,r9
    add r6,r6,r10
    add r7,r7,r11
    stm r12,{r4-r7}
    pop {r0,r4-r11,pc}
.size sha38_rounds,.-sha38_rounds
