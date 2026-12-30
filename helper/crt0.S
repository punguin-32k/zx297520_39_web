@ zx297520_39_web - startup stub for the dynamic uClibc AT helper (gsmtty)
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
@
    .syntax unified
    .arm
    .text
    .global _start
    .type _start, %function
_start:
    mov fp, #0
    mov lr, #0
    pop {r1}
    mov r2, sp
    push {r2}
    push {r0}
    ldr ip, =__z39_fini
    push {ip}
    ldr r0, =main
    ldr r3, =__z39_init
    b __uClibc_main
    .size _start, .-_start

    .section .init
    .global __z39_init
    .type __z39_init, %function
__z39_init:
    bx lr

    .section .fini
    .global __z39_fini
    .type __z39_fini, %function
__z39_fini:
    bx lr
