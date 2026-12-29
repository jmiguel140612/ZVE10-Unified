/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Entrada do módulo de kernel da dupla exposição. O método (desviar a chamada
 * write para dois descritores que não existem) é de dino2048/ZV-E10-Custom-LUT
 * @80c00a6, src/fl4_kmod/module_fl4.c. Aqui ele vem sozinho: nada do motor de cor
 * é carregado e nenhum código da câmera é alterado ao carregar.
 *
 * Não há saída: depois de carregado, o módulo fica até a câmera reiniciar.
 */
#include <stdint.h>
#include "de24_abi.h"

extern unsigned long kallsyms_lookup_name(const char *name);
extern void zvu_dupla_init(void);
extern long zvu_dupla_dispatch(unsigned int fd, const void *buf, unsigned long count);

#define NR_WRITE 4
typedef long (*escrita_t)(unsigned int, const void *, unsigned long);
static escrita_t escrita_original;

static long escrita(unsigned int fd, const void *buf, unsigned long count)
{
    if (fd == ZVC_FD_DE24_HOOK || fd == ZVC_FD_DE24_CTRL)
        return zvu_dupla_dispatch(fd, buf, count);
    return escrita_original(fd, buf, count);
}

int init_module(void)
{
    volatile uint32_t *tabela = (volatile uint32_t *)kallsyms_lookup_name("sys_call_table");
    if (!tabela || tabela[NR_WRITE] != (uint32_t)kallsyms_lookup_name("sys_write"))
        return -38; /* ausente, ou outro projeto já desviou a chamada */
    escrita_original = (escrita_t)(uintptr_t)tabela[NR_WRITE];
    zvu_dupla_init();
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    tabela[NR_WRITE] = (uint32_t)(uintptr_t)&escrita;
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    return 0;
}
