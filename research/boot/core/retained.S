.syntax unified
.cpu cortex-a9
.thumb
.text
.align 2
.global copy32k
.type copy32k,%function
.thumb_func
copy32k:
    push {r4-r9}
    mov r2,#1024
1:
    ldmia r1!,{r3-r9,r12}
    stmia r0!,{r3-r9,r12}
    subs r2,r2,#1
    bne 1b
    pop {r4-r9}
    bx lr
.size copy32k,.-copy32k
