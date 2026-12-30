/* SPDX-License-Identifier: GPL-3.0-or-later
 * Entradas dos desvios. Cada uma chama o nosso código, repete as instruções que o
 * desvio cobriu e volta ao ponto seguinte. Pontos e método de
 * dino2048/ZV-E10-Custom-LUT@80c00a6. */
    .syntax unified
    .arch armv7-a
    .arm
    .text

.macro inicio nome
    .global \nome
    .hidden \nome
    .type \nome, %function
    .p2align 2
\nome:
.endm

/* Salta para o endereço guardado em \var. Usa só r12, livre na entrada de função. */
.macro volta var
    ldr r12, 8f
9:  add r12, pc, r12
    ldr pc, [r12]
8:  .word \var - (9b + 8)
.endm

/* EventManager::push(Event *, bool): todo botão passa por aqui. */
inicio zvu_desvio_evento
    push {r0, r1, r2, r3, r4, lr}       /* r4 só para manter a pilha alinhada em 8 */
    mov r0, r1
    bl zvu_dupla_evento
    pop {r0, r1, r2, r3, r4, lr}
    push {r4, r5, r6, r7, r8, lr}
    sub sp, sp, #16
    mov r4, r0
    volta zvu_volta_evento

/* Gravação da foto em libmpr.so: r2 aponta para os dados da imagem pronta. */
inicio zvu_desvio_foto
    push {r0, r1, r2, r3, r7, lr}
    movw r0, #0x7e60
    mov r1, r2
    mov r2, #0x100
    mov r7, #4
    svc #0
    pop {r0, r1, r2, r3, r7, lr}
    push {r4, r5, r7, lr}
    sub sp, sp, #8
    mov r7, sp
    mov r4, r0
    volta zvu_volta_foto

/* Menu recebe a árvore (r0 menu, r1 raiz). O ponto fica depois do push da função. */
inicio zvu_desvio_raiz
    mov r4, r0                          /* a função já salvou r4 e vai usá-lo assim */
    push {r0, r1, r2, r3}
    bl zvu_menu_raiz
    pop {r0, r1, r2, r3}
    mov r7, sp
    cmp r1, #0
    beq 1f
    add r3, r0, #0x18400
    add r3, r3, #0x2ac
    str r1, [r3]
    volta zvu_volta_raiz
1:  volta zvu_volta_raiz_nula

/* OK numa linha (r0 menu, r1 item). */
inicio zvu_desvio_ok
    push {r0, r1, r2, r3, r4, lr}
    bl zvu_menu_ok
    cmp r0, #0
    pop {r0, r1, r2, r3, r4, lr}
    bne 1f
    add r3, r0, #0x18400
    add r3, r3, #0x2b0
    volta zvu_volta_ok
1:  mov r0, #0
    bx lr

/* Redesenho do menu: o nosso código roda e chama o original. */
inicio zvu_desvio_desenho
    b zvu_menu_desenho

inicio zvu_desenho_original
    add r3, r0, #0x18400
    add r3, r3, #0x2a8
    volta zvu_volta_desenho

/* A câmera vai mostrar uma tela (r0 registros, r1 quantos). */
inicio zvu_desvio_tela
    push {r0, r1, r2, r3, r4, lr}
    bl zvu_tela
    pop {r0, r1, r2, r3, r4, lr}
    push {r4, r5, r7, lr}
    mov r4, r1
    sub sp, sp, #24
    movw r1, #0x003b                    /* constante que a função lia ao lado do código */
    movt r1, #0x0080
    volta zvu_volta_tela

/* XavcMovieWriterFilter::SetParam: r1 aponta para os dados do vídeo. */
inicio zvu_desvio_param
    push {r0, r1, r2, r3, r4, lr}
    mov r0, r1
    bl zvu_video_param
    str r0, [sp, #4]
    pop {r0, r1, r2, r3, r4, lr}
    push {r3, r4, r5, r6, r7, lr}
    mov r4, r0
    mov r7, sp
    ldr r12, 6f                         /* texto que a função lia ao lado do código */
7:  add r12, pc, r12
    ldr r0, [r12]
    volta zvu_volta_param
6:  .word zvu_param_texto - (7b + 8)

    .section .note.GNU-stack, "", %progbits
