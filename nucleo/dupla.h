/* SPDX-License-Identifier: GPL-3.0-or-later
 * Entre o botão da dupla exposição (mod_dupla.c) e a aba do menu (mod_menu.c). */
#ifndef ZVU_DUPLA_H
#define ZVU_DUPLA_H
#include <stdint.h>

enum { ZVU_L_OBJ, ZVU_L_VIEW, ZVU_L_MPR, ZVU_L_OSAL, ZVU_N_LIBS };

/* Resultado de alternar: pronta, ou por que não ligou. */
enum { ZVU_DUPLA_OK, ZVU_DUPLA_SO_FOTO, ZVU_DUPLA_SO_JPEG, ZVU_DUPLA_SO_UNICA,
       ZVU_DUPLA_INTERVALO, ZVU_DUPLA_SORRISO, ZVU_DUPLA_FALTA, ZVU_DUPLA_ERRO, ZVU_DUPLA_REINICIAR };

#pragma GCC visibility push(hidden)
extern uint32_t zvu_dupla_modo, zvu_dupla_continua;
int zvu_dupla_alternar(void);
int zvu_dupla_armada(void);
/* 0 desligada, 1 esperando a primeira foto, 2 esperando a segunda. */
int zvu_dupla_fase(void);
void zvu_dupla_ajustar(void);

/* Troca de palavras em código ou dados de uma biblioteca carregada. */
/* Endereço de uma função pelo nome, ou 0. */
uint32_t zvu_simbolo(uint32_t lib, const char *nome);
/* Thread criada pela própria câmera: pode chamar funções dela. */
int zvu_thread(void *(*funcao)(void *));
uint32_t zvu_fn(uint32_t lib, uint32_t posicao);
int zvu_iguais(uint32_t onde, const uint32_t *original, uint32_t n);
int zvu_trocar(uint32_t onde, const uint32_t *original, const uint32_t *novo, uint32_t n);
int zvu_desviar(uint32_t onde, const uint32_t original[2], void (*destino)(void));

int zvu_painel_aberto(void);
int zvu_modo_filme(void);

/* Base da libmpr conferida, ou 0. */
uint32_t zvu_mpr(void);
/* 1 gravando vídeo, 0 não, -1 sem como saber. */
int zvu_gravando(void);

enum { ZVU_VIDEO_OK, ZVU_VIDEO_GRAVANDO, ZVU_VIDEO_DIFERENTE, ZVU_VIDEO_DESFEITO, ZVU_VIDEO_REINICIAR,
       ZVU_VIDEO_BLOQUEADO };
enum { ZVU_VIDEO_HD = 1, ZVU_VIDEO_4K = 2 };
/* Um bit por modo: "video=1" e "video4k=1" em /setting/zvu/modulos. */
extern uint32_t zvu_video_liberado;
/* 0, ZVU_VIDEO_HD ou ZVU_VIDEO_4K. */
int zvu_video_ligado(void);
/* Liga ou desliga o modo; ligar um desliga o outro. */
int zvu_video_alternar(uint32_t modo);

int zvu_trava_ligada(void);
int zvu_trava_alternar(void);

/* Graus + 1 para mostrar, ou 0. */
uint32_t zvu_temp_graus(void);
/* -1 se a leitura foi encerrada por falha. */
int zvu_temp_ligada(void);
int zvu_temp_alternar(void);

void zvu_ajustes_ler(void);
void zvu_ajustes_aplicar(void);
void zvu_ajustes_guardar(void);

/* 0 sem moldura, 1 9:16, 2 4:5, 3 1:1, 4 2.39:1. */
extern uint32_t zvu_tela_moldura;
int zvu_tela_instalar(uint32_t obj);
int zvu_menu_instalar(uint32_t view);
#pragma GCC visibility pop
#endif
