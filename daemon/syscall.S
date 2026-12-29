@ z39webd - device-side helper daemon for ZX297520 / MZ805 MiFi devices: JSON HTTP APIs, standalone web console and remote control
@ Copyright (C) punguin-32k 2010~2028
@
@ This program is free software: you can redistribute it and/or modify
@ it under the terms of the GNU Affero General Public License as published
@ by the Free Software Foundation, either version 3 of the License, or
@ (at your option) any later version.
@
@ This program is distributed in the hope that it will be useful,
@ but WITHOUT ANY WARRANTY; without even the implied warranty of
@ MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
@ GNU Affero General Public License for more details.
@
@ You should have received a copy of the GNU Affero General Public License
@ along with this program.  If not, see <https://www.gnu.org/licenses/>.
@
@ Contact us at punguin2023@163.com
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
