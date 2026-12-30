/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Trava a exposição enquanto o vídeo grava e solta ao parar, para o brilho não
 * variar no meio da cena. Se você já tinha travado à mão, nada muda.
 *
 * Lógica de nolan2628/ZVE10-Plugin@0a875f7 (zvp_rec_lock.c). Só a exposição: a
 * trava de branco já existe no módulo trava_awb. As funções da câmera são achadas
 * pelo nome, então não há endereço fixo que possa estar errado.
 */
#include <stdint.h>
#include "nucleo.h"
#include "dupla.h"

typedef uint32_t u32;

enum { TRAVADA = 0, SOLTA = 1 };
enum { S_NANOSLEEP = 162 };

static struct {
    int (*ler)(void);
    int (*mudar)(int);
    void (*abrir)(void *);
    int (*gravando)(void *, void *);
    void (*fechar)(void *);
} f;
static u32 ligada, viva;

static int achar(void)
{
    if (f.ler)
        return 1;
    f.mudar = (int (*)(int))(uintptr_t)zvu_simbolo(ZVU_L_VIEW, "_ZN24CmnViewModelWrpCameraAel6setAelEi");
    f.abrir = (void (*)(void *))(uintptr_t)zvu_simbolo(ZVU_L_VIEW, "_ZN18WrapperSettingUtilC1Ev");
    f.fechar = (void (*)(void *))(uintptr_t)zvu_simbolo(ZVU_L_VIEW, "_ZN18WrapperSettingUtilD1Ev");
    f.gravando = (int (*)(void *, void *))(uintptr_t)zvu_simbolo(
        ZVU_L_VIEW, "_ZN18WrapperSettingUtil16isMovieRecordingEP15ViewBaseProduct");
    if (!f.mudar || !f.abrir || !f.fechar || !f.gravando)
        return 0;
    f.ler = (int (*)(void))(uintptr_t)zvu_simbolo(ZVU_L_VIEW, "_ZN24CmnViewModelWrpCameraAel6getAelEv");
    return f.ler != 0;
}

static int gravando(void)
{
    uint64_t objeto[8];
    for (int i = 0; i < 8; i++)
        ((volatile uint64_t *)objeto)[i] = 0;
    f.abrir(objeto);
    int r = f.gravando(objeto, 0);
    f.fechar(objeto);
    return r != 0;
}

int zvu_gravando(void) { return achar() ? gravando() : -1; }

/* Um passo da vigia. */
static void passo(int *antes, int *nossa)
{
    int agora = __atomic_load_n(&ligada, __ATOMIC_ACQUIRE) && gravando();
    if (agora && !*antes && f.ler() == SOLTA) {
        f.mudar(TRAVADA);
        *nossa = 1;
    } else if (!agora && *nossa) {
        f.mudar(SOLTA);
        *nossa = 0;
    }
    *antes = agora;
}

static void *vigia(void *nada)
{
    static const long pausa[2] = { 0, 100000000 };
    int antes = 0, nossa = 0;
    do {
        do {
            passo(&antes, &nossa);
            zvu_sys(S_NANOSLEEP, (long)pausa, 0, 0, 0);
        } while (__atomic_load_n(&ligada, __ATOMIC_ACQUIRE) || nossa);
        __atomic_store_n(&viva, 0, __ATOMIC_SEQ_CST);
        /* Religada bem na saída: continua, em vez de ficar sem vigia. */
    } while (__atomic_load_n(&ligada, __ATOMIC_SEQ_CST) && !__atomic_exchange_n(&viva, 1, __ATOMIC_SEQ_CST));
    return nada;
}

int zvu_trava_ligada(void) { return (int)ligada; }

/* Devolve 0 se a câmera não tiver as funções esperadas. */
int zvu_trava_alternar(void)
{
    if (ligada) {
        __atomic_store_n(&ligada, 0, __ATOMIC_RELEASE);
        return 1;
    }
    if (!achar())
        return 0;
    __atomic_store_n(&ligada, 1, __ATOMIC_SEQ_CST);
    if (__atomic_exchange_n(&viva, 1, __ATOMIC_SEQ_CST))
        return 1;
    if (zvu_thread(vigia))
        return 1;
    viva = ligada = 0;
    return 0;
}
