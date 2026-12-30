/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Vídeo 1080p em 4:2:2, 8 bits, 100 Mb/s. Ganha cor, não profundidade: a câmera
 * já reduziu a imagem para 8 bits antes deste ponto.
 *   - com XAVC S HD 24p/30p: 1080p de todo o quadro;
 *   - com XAVC S 4K 24p/30p: 1080p a partir da leitura em 4.9K.
 *
 * O 4K em 4:2:2 está pronto, mas travado: ver tabela_4k422.h.
 *
 * Os endereços e a sequência são os de nolan2628/ZVE10-Plugin@0a875f7
 * (zvp_hires.c), que cita ivica00/bionz-x-research (licença MIT, ver
 * tabela_422.h). Troca código e tabelas do processador de imagem só na memória:
 * some ao desligar. Diferenças: aqui só se parte dos bytes de fábrica, nunca com
 * vídeo gravando, e nunca liga sozinho na partida.
 */
#include <stdint.h>
#include "nucleo.h"
#include "dupla.h"
#include "tabela_4k422.h"

typedef uint32_t u32;

enum { S_OPEN = 5, S_CLOSE, S_MUNMAP = 91, S_MMAP2 = 192 };
enum { O_RDWR = 2, O_SYNC = 04010000, O_CLOEXEC = 02000000 };
enum { AVCAM = 0x035c6000, PARAM = 0x006376d8, PARAM_TEXTO = 0x00637948 };
enum { N_PARAM = 92 / 4, P_MODO = 0, P_LARGURA = 4, P_ALTURA = 5, MODO_HD_50M = 52 };

#pragma GCC visibility push(hidden)
extern void zvu_desvio_param(void);
u32 zvu_volta_param, zvu_param_texto;
#pragma GCC visibility pop

/* 0 desligado, 1 HD, 2 4K. */
static u32 ligado, desviado, estragado;
#if defined(ZVU_TESTE) || ZVU_4K_CONFERIDO
enum { ULTIMO = 2 };
#else
enum { ULTIMO = 1 };
#endif
static const Ponto422 *ponto(u32 modo, int i) { return modo == 2 ? &tabela_4k422[i] : &tabela_422[i]; }
static int total(u32 modo) { return modo == 2 ? N_4K422 : N_422; }

static volatile uint8_t *abrir(long fd, u32 pa)
{
    long m = zvu_sys6(S_MMAP2, 0, 4096, 3, 1 /* SHARED */, fd, (long)(pa >> 12));
    return (unsigned long)m < 0xfffff000ul ? (volatile uint8_t *)m : 0;
}
static void fechar(volatile uint8_t *p) { zvu_sys(S_MUNMAP, (long)p, 4096, 0, 0); }

static int iguais(volatile uint8_t *p, const uint8_t *q, u32 n)
{
    for (u32 i = 0; i < n; i++)
        if (p[i] != q[i])
            return 0;
    return 1;
}

/* Nos maiores pedaços alinhados, para nenhuma instrução ficar pela metade. */
static void copiar(volatile uint8_t *d, const uint8_t *s, u32 n)
{
    while (n) {
        u32 k = !((uintptr_t)d & 3) && n >= 4 ? 4 : !((uintptr_t)d & 1) && n >= 2 ? 2 : 1;
        if (k == 4)
            *(volatile u32 *)(volatile void *)d = (u32)s[0] | (u32)s[1] << 8 | (u32)s[2] << 16 | (u32)s[3] << 24;
        else if (k == 2)
            *(volatile uint16_t *)(volatile void *)d = (uint16_t)(s[0] | s[1] << 8);
        else
            *d = *s;
        d += k, s += k, n -= k;
    }
}

/* A área é mesmo a do programa 2.03 da câmera? */
static int cabecalho(long fd)
{
    volatile uint8_t *p = abrir(fd, AVCAM);
    if (!p)
        return 0;
    volatile u32 *w = (volatile u32 *)(volatile void *)p;
    int ok = w[0] == 0xea00000a && w[1] == 0x4c49524f && w[2] == 4 && w[46] == 0x64560700 && w[47] == 0x000d7a20;
    fechar(p);
    return ok;
}

/* 1 de fábrica, 2 trocado, 3 os dois (ponto que não muda), 0 outro. */
static int situacao(long fd, const Ponto422 *t)
{
    volatile uint8_t *p = abrir(fd, t->pa);
    if (!p)
        return 0;
    int r = iguais(p + (t->pa & 4095), t->antes, t->n) | iguais(p + (t->pa & 4095), t->novo, t->n) << 1;
    fechar(p);
    return r;
}

static int escrever(long fd, const Ponto422 *t, const uint8_t *b)
{
    volatile uint8_t *p = abrir(fd, t->pa);
    if (!p)
        return 0;
    volatile uint8_t *d = p + (t->pa & 4095);
    if (!iguais(d, b, t->n)) {
        __sync_synchronize();
        copiar(d, b, t->n);
        __sync_synchronize();
    }
    int ok = iguais(d, b, t->n);
#ifdef ZVU_TESTE
    volatile u32 *falha = (volatile u32 *)0x60000f00u;
    if (*falha && !--*falha)
        ok = 0;
#endif
    fechar(p);
    return ok;
}

static int restaurar(long fd, u32 modo, int de)
{
    int ok = 1;
    for (int i = de; i >= 0; i--)
        ok &= escrever(fd, ponto(modo, i), ponto(modo, i)->antes);
    return ok;
}

static int trocar(long fd)
{
    if (!cabecalho(fd))
        return ZVU_VIDEO_DIFERENTE;
    u32 modo = ligado + 1;
    if (ligado) {
        for (int i = 0; i < total(ligado); i++)
            if (!situacao(fd, ponto(ligado, i)))
                return ZVU_VIDEO_DIFERENTE;
        if (!restaurar(fd, ligado, total(ligado) - 1)) {
            estragado = 1;
            return ZVU_VIDEO_REINICIAR;
        }
        __atomic_store_n(&ligado, 0, __ATOMIC_RELEASE);
        if (modo > ULTIMO)
            return ZVU_VIDEO_OK;
    }
    for (int i = 0; i < total(modo); i++)
        if (!(situacao(fd, ponto(modo, i)) & 1))
            return ZVU_VIDEO_DIFERENTE;
    for (int i = 0; i < total(modo); i++)
        if (!escrever(fd, ponto(modo, i), ponto(modo, i)->novo)) {
            if (restaurar(fd, modo, i))
                return ZVU_VIDEO_DESFEITO;
            estragado = 1;
            return ZVU_VIDEO_REINICIAR;
        }
    __atomic_store_n(&ligado, modo, __ATOMIC_RELEASE);
    return ZVU_VIDEO_OK;
}

/* O gravador recebe o tamanho do vídeo. No modo 4K a imagem agora é 1080p; com o
 * tamanho antigo o arquivo sairia errado e, segundo o autor, a câmera cairia. */
__attribute__((used, visibility("hidden"))) const u32 *zvu_video_param(const u32 *p)
{
    static u32 copia[N_PARAM];
    if (!p || __atomic_load_n(&ligado, __ATOMIC_ACQUIRE) != 1 || p[P_LARGURA] != 3840 || p[P_ALTURA] != 2160)
        return p;
    for (int i = 0; i < N_PARAM; i++)
        ((volatile u32 *)copia)[i] = p[i];
    copia[P_MODO] = MODO_HD_50M;
    copia[P_LARGURA] = 1920;
    copia[P_ALTURA] = 1080;
    return copia;
}

u32 zvu_video_liberado;

int zvu_video_ligado(void) { return (int)ligado; }

int zvu_video_alternar(void)
{
    static const u32 original[2] = { 0x4604b5f8, 0x489aaf00 };
    if (!zvu_video_liberado)
        return ZVU_VIDEO_BLOQUEADO;
    if (estragado)
        return ZVU_VIDEO_REINICIAR;
    if (zvu_gravando() != 0)
        return ZVU_VIDEO_GRAVANDO;
    if (!desviado) {
        u32 mpr = zvu_mpr();
        if (!mpr || !zvu_iguais(mpr + PARAM, original, 2))
            return ZVU_VIDEO_DIFERENTE;
        zvu_param_texto = *(const u32 *)(uintptr_t)(mpr + PARAM_TEXTO);
        zvu_volta_param = mpr + PARAM + 9;
        if (!zvu_param_texto || !zvu_desviar(mpr + PARAM, original, zvu_desvio_param))
            return ZVU_VIDEO_DIFERENTE;
        desviado = 1;
    }
    long fd = zvu_sys(S_OPEN, (long)"/dev/mem", O_RDWR | O_SYNC | O_CLOEXEC, 0, 0);
    if (fd < 0)
        return ZVU_VIDEO_DIFERENTE;
    int r = trocar(fd);
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
    return r;
}
