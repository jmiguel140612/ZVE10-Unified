/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Adapta o ZV-E10-Mods, de dino2048, ao núcleo. O código original entra sem
 * alterações; daqui saem as diferenças:
 *   - quem decide se ele roda é o núcleo, não o zvm_init original;
 *   - ele não cria nem grava arquivos: zvm_sys recusa;
 *   - o Wi-Fi de 5 GHz fica sempre desligado.
 */
#include "nucleo.h"

static void zvm_init(void);
#include "../terceiros/zv-e10-mods/zvm.c"

enum { EACCES = 13, ENOSYS = 38 };

/* Lista fechada do que o módulo pode pedir ao kernel. */
long zvm_sys(long n, long a, long b, long c, long d, long e, long f)
{
    switch (n) {
    case 5: /* open: só leitura. O registro em /tmp do original cai aqui. */
        if (b != 0)
            return -EACCES;
        break;
    case 3:   /* read */
    case 6:   /* close */
    case 91:  /* munmap */
    case 125: /* mprotect */
    case 162: /* nanosleep */
    case 192: /* mmap2 */
    case 219: /* mincore */
    case CACHEFLUSH:
        break;
    default:
        return -ENOSYS;
    }
    return zvu_sys6(n, a, b, c, d, e, f);
}

long zvm_clone(void *pilha)
{
    return zvu_criar_thread(pilha, zvm_worker);
}

void zvu_exposicao_iniciar(unsigned modulos)
{
    static unsigned char pilha[0x4000] __attribute__((aligned(16)));

    config.exposure = !!(modulos & ZVU_MOD_EXPOSICAO);
    config.awb_lock = !!(modulos & ZVU_MOD_TRAVA_AWB);
    config.mfnr = !!(modulos & ZVU_MOD_MFNR);
    config.wifi_5g = 0;
    if (!pending())
        return;
    try_install(read_maps());
    /* As bibliotecas de menu costumam ser carregadas depois; a thread espera por elas. */
    if (pending())
        zvm_clone(pilha + sizeof(pilha));
}
