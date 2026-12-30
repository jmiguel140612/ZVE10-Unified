/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Lembra as escolhas da aba depois de desligar a câmera. A dupla exposição em si
 * nunca é lembrada: ligar a câmera e já fundir duas fotos seria uma surpresa.
 *
 * Vale a regra do núcleo: nada é criado nem muda de tamanho. O instalador deixa
 * um arquivo de 6 bytes pronto e aqui só se trocam esses bytes. Sem o arquivo, ou
 * com outro tamanho, as escolhas valem até desligar, como antes.
 *
 *   modo de mistura 0-6, repetir 0-1, trava 0-1, moldura 0-4, temperatura 0-1, \n
 */
#include <stdint.h>
#include "nucleo.h"
#include "dupla.h"

typedef uint32_t u32;

#define ARQ_AJUSTES "/setting/zvu/ajustes"
enum { S_READ = 3, S_WRITE, S_OPEN, S_CLOSE, S_FSYNC = 118, S_NANOSLEEP = 162 };
enum { O_WRONLY = 1, O_NOFOLLOW = 0100000, O_CLOEXEC = 02000000 };
enum { N = 5, TAM = 6 };
#define P(x) ((long)(x))

static char gravado[TAM + 2];
static u32 disponivel, mudancas, viva, trava_pedida, temp_pedida;

/* Chamada pela thread do núcleo, antes de a aba existir. */
void zvu_ajustes_ler(void)
{
    static const char maximo[N + 1] = "61141";
    long fd = zvu_sys(S_OPEN, P(ARQ_AJUSTES), O_CLOEXEC | O_NOFOLLOW, 0, 0);
    if (fd < 0)
        return;
    long n = zvu_sys(S_READ, fd, P(gravado), TAM + 1, 0);
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
    disponivel = n == TAM;
    if (!disponivel || gravado[N] != '\n')
        return;
    for (int i = 0; i < N; i++)
        if (gravado[i] < '0' || gravado[i] > maximo[i])
            return;
    zvu_dupla_modo = (u32)(gravado[0] - '0');
    zvu_dupla_continua = (u32)(gravado[1] - '0');
    trava_pedida = (u32)(gravado[2] - '0');
    zvu_tela_moldura = (u32)(gravado[3] - '0');
    temp_pedida = (u32)(gravado[4] - '0');
}

/* Na primeira tela, numa thread da câmera: as duas funções abrem threads dela.
 * É cedo de propósito: se uma delas travar a partida, o contador percebe. */
void zvu_ajustes_aplicar(void)
{
    if (__atomic_exchange_n(&trava_pedida, 0, __ATOMIC_ACQ_REL) && !zvu_trava_ligada())
        zvu_trava_alternar();
    if (__atomic_exchange_n(&temp_pedida, 0, __ATOMIC_ACQ_REL) && !zvu_temp_ligada())
        zvu_temp_alternar();
}

static void gravar(void)
{
    char t[TAM] = { (char)('0' + zvu_dupla_modo), (char)('0' + zvu_dupla_continua),
                    (char)('0' + (zvu_trava_ligada() != 0)), (char)('0' + zvu_tela_moldura),
                    (char)('0' + (zvu_temp_ligada() > 0)), '\n' };
    int igual = 1;
    for (int i = 0; i < TAM; i++)
        igual &= gravado[i] == t[i];
    if (igual)
        return;
    long fd = zvu_sys(S_OPEN, P(ARQ_AJUSTES), O_WRONLY | O_NOFOLLOW | O_CLOEXEC, 0, 0);
    if (fd < 0)
        return;
    if (zvu_sys(S_WRITE, fd, P(t), TAM, 0) == TAM && zvu_sys(S_FSYNC, fd, 0, 0, 0) == 0)
        for (int i = 0; i < TAM; i++)
            gravado[i] = t[i];
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
}

/* Espera um segundo sem mudanças: passar por sete modos grava uma vez só. */
static void *gravador(void *nada)
{
    static const long pausa[2] = { 1, 0 };
    u32 v;
    do {
        do {
            v = __atomic_load_n(&mudancas, __ATOMIC_SEQ_CST);
            zvu_sys(S_NANOSLEEP, P(pausa), 0, 0, 0);
        } while (v != __atomic_load_n(&mudancas, __ATOMIC_SEQ_CST));
        gravar();
        __atomic_store_n(&viva, 0, __ATOMIC_SEQ_CST);
    } while (v != __atomic_load_n(&mudancas, __ATOMIC_SEQ_CST) && !__atomic_exchange_n(&viva, 1, __ATOMIC_SEQ_CST));
    return nada;
}

void zvu_ajustes_guardar(void)
{
    if (!disponivel)
        return;
    __atomic_fetch_add(&mudancas, 1, __ATOMIC_SEQ_CST);
    if (!__atomic_exchange_n(&viva, 1, __ATOMIC_SEQ_CST) && !zvu_thread(gravador))
        __atomic_store_n(&viva, 0, __ATOMIC_SEQ_CST);
}
