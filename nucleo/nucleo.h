/* SPDX-License-Identifier: GPL-3.0-or-later
 * Ligações internas do núcleo. */
#ifndef ZVU_NUCLEO_H
#define ZVU_NUCLEO_H

#include "decisao.h"

/* Só na RAM (ZVU_RAM), tudo fica numa pasta que some com a energia. */
#ifdef ZVU_RAM
#define ZVU_PASTA "/tmp_bt/zvu/"
#else
#define ZVU_PASTA "/setting/zvu/"
#endif

long zvu_sys(long n, long a, long b, long c, long d);
long zvu_sys6(long n, long a, long b, long c, long d, long e, long f);
long zvu_criar_thread(void *topo_da_pilha, void (*funcao)(void));

void zvu_exposicao_iniciar(unsigned modulos);
void zvu_dupla_iniciar(void);
/* Uma tentativa: 1 pronta, 0 recusada, -1 bibliotecas ainda ausentes. */
int zvu_dupla_tentar(void);

#endif
