@ long syscall6(long n, long a, long b, long c, long d, long e, long f)
@ ARM AAPCS: r0=n r1=a r2=b r3=c [sp]=d [sp+4]=e [sp+8]=f
    .text
    .thumb
    .syntax unified
    .global syscall6
    .type syscall6, %function
    .thumb_func
syscall6:
    push    {r4, r5, r6, r7, lr}
    ldr     r4, [sp, #20]        @ d
    ldr     r5, [sp, #24]        @ e
    ldr     r6, [sp, #28]        @ f
    mov     r7, r0
    mov     r0, r1
    mov     r1, r2
    mov     r2, r3
    mov     r3, r4
    mov     r4, r5
    mov     r5, r6
    svc     #0
    pop     {r4, r5, r6, r7, pc}
    .size syscall6, .-syscall6
