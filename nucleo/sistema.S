/* SPDX-License-Identifier: GPL-3.0-or-later
 * Chamadas ao kernel sem libc, para o núcleo não depender da glibc da câmera. */
    .syntax unified
    .arch armv7-a
    .arm
    .text

/* long zvu_sys(long n, long a, long b, long c, long d) */
    .global zvu_sys
    .hidden zvu_sys
    .type zvu_sys, %function
zvu_sys:
    push {r4, r7}
    mov r7, r0
    mov r0, r1
    mov r1, r2
    mov r2, r3
    ldr r3, [sp, #8]
    svc #0
    pop {r4, r7}
    bx lr
    .size zvu_sys, . - zvu_sys

/* long zvu_criar_vigia(void *topo_da_pilha)
 * CLONE_VM|FS|FILES|SIGHAND|THREAD|SYSVSEM: thread simples do mesmo processo. */
    .global zvu_criar_vigia
    .hidden zvu_criar_vigia
    .type zvu_criar_vigia, %function
zvu_criar_vigia:
    push {r4, r7}
    mov r1, r0
    movw r0, #0x0f00
    movt r0, #0x0005
    mov r2, #0
    mov r3, #0
    mov r4, #0
    mov r7, #120
    svc #0
    cmp r0, #0
    beq 1f
    pop {r4, r7}
    bx lr
1:  bl zvu_vigia
    mov r0, #0
    mov r7, #1          /* exit: encerra só esta thread */
    svc #0
    udf #0
    .size zvu_criar_vigia, . - zvu_criar_vigia

    .section .note.GNU-stack, "", %progbits
