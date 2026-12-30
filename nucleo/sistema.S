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

/* long zvu_sys6(long n, long a, long b, long c, long d, long e, long f) */
    .global zvu_sys6
    .hidden zvu_sys6
    .type zvu_sys6, %function
zvu_sys6:
    push {r4-r7}
    mov r7, r0
    mov r0, r1
    mov r1, r2
    mov r2, r3
    add r6, sp, #16
    ldm r6, {r3-r5}
    svc #0
    pop {r4-r7}
    bx lr
    .size zvu_sys6, . - zvu_sys6

/* long zvu_criar_thread(void *topo_da_pilha, void (*funcao)(void))
 * CLONE_VM|FS|FILES|SIGHAND|THREAD|SYSVSEM: thread simples do mesmo processo. */
    .global zvu_criar_thread
    .hidden zvu_criar_thread
    .type zvu_criar_thread, %function
zvu_criar_thread:
    push {r4, r5, r7, lr}
    mov r5, r1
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
    pop {r4, r5, r7, pc}
1:  blx r5
    mov r0, #0
    mov r7, #1          /* exit: encerra só esta thread */
    svc #0
    udf #0
    .size zvu_criar_thread, . - zvu_criar_thread

#ifdef ZVU_RAM
/* Entrada usada por ram/entrar.c, que espera a parada e lê a resposta em r0. */
    .global zvu_ram_porta
    .hidden zvu_ram_entrar
    .type zvu_ram_porta, %function
zvu_ram_porta:
    bl zvu_ram_entrar
    .inst 0xe7f001f0
    b .
    .size zvu_ram_porta, . - zvu_ram_porta
#endif

    .section .note.GNU-stack, "", %progbits
