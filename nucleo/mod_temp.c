/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Temperatura do corpo da câmera na tela, para vídeos longos.
 *
 * Lê pelo serviço de mensagens da própria câmera, como em
 * nolan2628/ZVE10-Plugin@0a875f7 (zvp_temp.c). O sensor dá um número de 0 a 1023
 * que cai quando esquenta; a conversão supõe pull-up de 4,7k, NTC de 10k e
 * beta 3435. O autor estima erro de 2 a 3 graus. Não é o sensor de imagem.
 *
 * As mensagens saem de uma reserva pequena, dividida com a gravação de vídeo. Por
 * isso cada uma é devolvida, e uma falha na devolução encerra a leitura de vez.
 */
#include <stdint.h>
#include "nucleo.h"
#include "dupla.h"

typedef uint32_t u32;

enum { MENSAGEM = 0x92026f, TAMANHO = 64, SENSOR_CORPO = 28 };
enum { S_NANOSLEEP = 162 };

static int (*pedir)(u32, void **, u32, u32);
static int (*enviar)(u32, void *);
static int (*devolver)(u32, void *);
static u32 ligada, viva, quebrada, graus;

/* Décimos de grau para 0, 16, 32... 1024. */
static const int16_t tabela[65] = {
    1200, 1200, 1200, 1200, 1200, 1200, 1200, 1200, 1163, 1103,
    1051, 1004, 962, 923, 886, 853, 821, 791, 763, 736,
    711, 686, 662, 640, 618, 596, 575, 555, 535, 515,
    496, 477, 459, 440, 422, 404, 386, 368, 350, 332,
    314, 296, 278, 259, 241, 222, 202, 183, 163, 142,
    121, 99, 75, 51, 26, -2, -31, -63, -98, -138,
    -185, -242, -318, -400, -400,
};

/* Graus + 1, ou 0 se a leitura não faz sentido. */
static u32 converter(u32 bruto)
{
    if (bruto < 20 || bruto > 1015)
        return 0;
    int a = tabela[bruto >> 4], b = tabela[(bruto >> 4) + 1];
    int d = a + ((b - a) * (int)(bruto & 15) >> 4);
    if (d < 0 || d >= 990)
        return 0;
    return (u32)(d + 5) / 10 + 1;
}

static u32 medir(void)
{
    void *m = 0;
    u32 r = 0;
    if (pedir(MENSAGEM, &m, TAMANHO, 1) != 0 || !m)
        return 0;
    volatile uint8_t *b = m;
    for (int i = 0; i < TAMANHO; i++)
        b[i] = 0;
    b[0] = b[1] = 1;
    b[0x1a] = SENSOR_CORPO;
    if (enviar(MENSAGEM, m) == 0)
        r = converter((u32)b[0x10] | (u32)b[0x11] << 8);
    if (devolver(MENSAGEM, m) != 0)
        quebrada = 1;
    return r;
}

static void *vigia(void *nada)
{
    static const long pausa[2] = { 2, 0 };
    do {
        while (__atomic_load_n(&ligada, __ATOMIC_ACQUIRE) && !quebrada) {
            __atomic_store_n(&graus, medir(), __ATOMIC_RELEASE);
            zvu_sys(S_NANOSLEEP, (long)pausa, 0, 0, 0);
        }
        __atomic_store_n(&viva, 0, __ATOMIC_SEQ_CST);
        /* Religada bem na saída: continua, em vez de ficar sem leitura. */
    } while (!quebrada && __atomic_load_n(&ligada, __ATOMIC_SEQ_CST) &&
             !__atomic_exchange_n(&viva, 1, __ATOMIC_SEQ_CST));
    return nada;
}

u32 zvu_temp_graus(void)
{
    return ligada && !quebrada ? __atomic_load_n(&graus, __ATOMIC_ACQUIRE) : 0;
}

int zvu_temp_ligada(void) { return quebrada ? -1 : (int)ligada; }

int zvu_temp_alternar(void)
{
    if (quebrada)
        return 0;
    if (ligada) {
        __atomic_store_n(&ligada, 0, __ATOMIC_SEQ_CST);
        return 1;
    }
    pedir = (int (*)(u32, void **, u32, u32))(uintptr_t)zvu_simbolo(ZVU_L_OSAL, "osal_valloc_msg_wait");
    enviar = (int (*)(u32, void *))(uintptr_t)zvu_simbolo(ZVU_L_OSAL, "osal_snd_sync_msg");
    devolver = (int (*)(u32, void *))(uintptr_t)zvu_simbolo(ZVU_L_OSAL, "osal_free_msg");
    if (!pedir || !enviar || !devolver)
        return 0;
    graus = 0;
    __atomic_store_n(&ligada, 1, __ATOMIC_SEQ_CST);
    if (__atomic_exchange_n(&viva, 1, __ATOMIC_SEQ_CST) || zvu_thread(vigia))
        return 1;
    viva = ligada = 0;
    return 0;
}
