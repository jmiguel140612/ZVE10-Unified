/* SPDX-License-Identifier: GPL-3.0-or-later
 * Tudo o que o motor usa de fora: funções internas do sistema de imagem, kernel e
 * registradores. Na simulação, testes/dupla/sim.c fornece substitutos. */
#ifndef ZVU_PLATAFORMA_H
#define ZVU_PLATAFORMA_H
#include <stdint.h>

/* sa_mle_v5, publicado em dino2048/ZV-E10-Custom-LUT@80c00a6. */
#define SA_PROGRAMA_LEN 17284u

typedef struct { uint32_t endereco, crc; } Impressao;

#ifdef ZVU_SIM
#include "sim.h"
#else
extern unsigned long kallsyms_lookup_name(const char *name);

#define SA_PROGRAMA_CRC 0x5939bac7u
#define BARREIRA() __asm__ volatile(".inst 0xf57ff04f" ::: "memory") /* dsb */
#define SA_MMIO ((volatile uint32_t *)(uintptr_t)0xF35C0000u)
#define VTAB_VALIDA(v) ((v) >= 0x63000000u && (v) < 0x66000000u)
#define TRAVAR(x) __sync_bool_compare_and_swap(&(x), 0u, 1u)
#define SOLTAR(x) __sync_lock_release(&(x))

/* Endereços em /system/av-cam.bin, os mesmos de mapa/dupla_exposicao.toml. */
#define RT(tipo, nome) ((tipo)(uintptr_t)(END_##nome | 1u))
enum {
    END_tslp_tsk = 0x635df07c, END_wup_tsk = 0x635df098, END_get_tid = 0x635df454,
    END_send_msg = 0x635df64c, END_alloc_msg = 0x635df710, END_get_vph = 0x63723438,
    END_dmm_alloc = 0x6396fb34, END_dmm_free = 0x6396ffd0, END_dmm_open = 0x63970228,
    END_dmm_close = 0x63970380, END_jopen = 0x63a2aa30, END_jclose = 0x63a2aaa4,
    END_jqtab = 0x63a2acfc, END_resize = 0x63a4b274, END_sa_modo = 0x63aa0760,
    END_sa_config = 0x63aa0814, END_sa_ligar = 0x63aa08f4, END_sa_rodar = 0x63aa0978,
    END_sa_base = 0x63aa09bc, END_sa_programa = 0x63aa0b60, END_sa_caixa = 0x63aa0e2c,
    END_conv = 0x63c48e0c, END_jenc = 0x63dbc3fe, END_jana = 0x63dbc472, END_jdec = 0x63dbc4c6,
};
#include "impressoes.h"
#endif
#endif
