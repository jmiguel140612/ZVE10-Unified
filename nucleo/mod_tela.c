/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Desenha por cima da imagem do visor, só na tela da câmera:
 *   - moldura de proporção, para enquadrar Reels, retrato, quadrado e cinema;
 *   - temperatura do corpo, lida por mod_temp.c;
 *   - aviso "1/2" ou "2/2" quando a dupla exposição está ligada.
 * Fotos e vídeos não mudam.
 *
 * O ponto de entrada e as funções de imagem são os de
 * dino2048/ZV-E10-Custom-LUT@80c00a6 (osd_hud.c). A área útil de 640x428 em foto
 * e 640x360 em vídeo é a relatada por nolan2628/ZVE10-Plugin (zvp_aspect.c).
 */
#include <stdint.h>
#include "nucleo.h"
#include "dupla.h"

typedef uint32_t u32;

enum { OBJ_TELA = 0x006fb28c, OBJ_IMG_PASSO = 0x0069ce05, OBJ_IMG_FORMATO = 0x0069ce65,
       OBJ_IMG_MEMORIA = 0x0069cef5 };
enum { LIMPEZAS = 6 }; /* a câmera alterna entre buffers: apagar em todos */

#pragma GCC visibility push(hidden)
extern void zvu_desvio_tela(void);
u32 zvu_volta_tela;
u32 zvu_tela_moldura;
#pragma GCC visibility pop

typedef struct { uint8_t *p; u32 passo, w, h; int formato; } Imagem;
typedef struct { u32 x, y, w, h; } Area;

static u32 trava, desenhada, limpar_moldura, aviso, limpar_aviso, temp, limpar_temp, vez;
static int em_filme;

static void bloco(const Imagem *m, u32 x, u32 y, u32 w, u32 h, u32 cor)
{
    for (u32 j = y; j < y + h && j < m->h; j++)
        for (u32 i = x; i < x + w && i < m->w; i++) {
            /* Só dois valores, iguais em qualquer ordem de canais: tudo 1 ou tudo 0. */
            if (m->formato == 1)
                ((volatile uint16_t *)(void *)(m->p + j * m->passo))[i] = (uint16_t)cor;
            else
                ((volatile u32 *)(void *)(m->p + j * m->passo))[i] = cor;
        }
}

/* Maior área da proporção pedida, centrada na área útil do visor. */
static Area calcular(const Imagem *m, u32 qual, int filme)
{
    /* largura/altura, ou altura/largura na última, em 1/65536 */
    static const u32 razao[4] = { 36864, 52429, 65536, 27421 };
    Area a = { 0, filme ? m->h * 34 / 480 : 0, m->w, filme ? m->h * 360 / 480 : m->h * 428 / 480 };
    if (qual == 4) {
        u32 h = (a.w * razao[3] >> 16) & ~1u;
        a.y += (a.h - h) / 2;
        a.h = h;
    } else {
        u32 w = (a.h * razao[qual - 1] >> 16) & ~1u;
        a.x = (a.w - w) / 2;
        a.w = w;
    }
    return a;
}

static void moldura(const Imagem *m, u32 qual, int filme, u32 cor)
{
    Area a = calcular(m, qual, filme);
    bloco(m, a.x, a.y, a.w, 2, cor);
    bloco(m, a.x, a.y + a.h - 2, a.w, 2, cor);
    bloco(m, a.x, a.y + 2, 2, a.h - 4, cor);
    bloco(m, a.x + a.w - 2, a.y + 2, 2, a.h - 4, cor);
}

enum { BARRA = 10, GRAU, LETRA_C };
static void letra(const Imagem *m, u32 x, u32 y, int qual)
{
    static const uint8_t forma[13][7] = {
        { 14, 17, 19, 21, 25, 17, 14 }, { 4, 12, 4, 4, 4, 4, 14 }, { 14, 17, 1, 2, 4, 8, 31 },
        { 14, 17, 1, 6, 1, 17, 14 }, { 2, 6, 10, 18, 31, 2, 2 }, { 31, 16, 30, 1, 1, 17, 14 },
        { 6, 8, 16, 30, 17, 17, 14 }, { 31, 1, 2, 4, 8, 8, 8 }, { 14, 17, 17, 14, 17, 17, 14 },
        { 14, 17, 17, 15, 1, 2, 12 },
        { 1, 1, 2, 4, 8, 16, 16 }, { 12, 18, 18, 12, 0, 0, 0 }, { 14, 17, 16, 16, 16, 17, 14 } };
    for (u32 j = 0; j < 7; j++)
        for (u32 i = 0; i < 5; i++)
            if (forma[qual][j] & (16u >> i))
                bloco(m, x + i * 3, y + j * 3, 3, 3, ~0u);
}

/* estado: 1 esperando a primeira foto, 2 esperando a segunda. */
static void desenhar_aviso(const Imagem *m, u32 estado)
{
    const u32 x = m->w - 76, y = m->h * 80 / 480;
    bloco(m, x, y, 57, 21, 0);
    if (!estado)
        return;
    letra(m, x, y, (int)estado);
    letra(m, x + 21, y, BARRA);
    letra(m, x + 42, y, 2);
}

static void desenhar_temp(const Imagem *m, u32 t)
{
    const u32 x = m->w - 97, y = m->h * 110 / 480;
    bloco(m, x, y, 78, 21, 0);
    if (!t--)
        return;
    u32 dezena = t / 10;
    if (dezena)
        letra(m, x, y, (int)dezena);
    letra(m, x + 21, y, (int)(t - dezena * 10));
    letra(m, x + 42, y, GRAU);
    letra(m, x + 63, y, LETRA_C);
}

static int abrir(const uint8_t *r, Imagem *m)
{
    void *bmp = *(void *const *)(const void *)(r + 0x1c);
    int16_t passo = 0;
    void *p = 0;
    m->h = *(const uint16_t *)(const void *)(r + 4);
    m->w = *(const uint16_t *)(const void *)(r + 6);
    m->formato = 0;
    if (!bmp || m->w < 320 || m->h < 240 || m->w > 1280 || m->h > 960)
        return 0;
    ((int (*)(void *, int *))(uintptr_t)zvu_fn(ZVU_L_OBJ, OBJ_IMG_FORMATO))(bmp, &m->formato);
    ((int (*)(void *, int16_t *))(uintptr_t)zvu_fn(ZVU_L_OBJ, OBJ_IMG_PASSO))(bmp, &passo);
    ((int (*)(void *, void **))(uintptr_t)zvu_fn(ZVU_L_OBJ, OBJ_IMG_MEMORIA))(bmp, &p);
    m->p = p;
    m->passo = (u32)passo;
    return p && passo > 0 && (m->formato == 1 || m->formato == 2) &&
           m->passo >= m->w * (m->formato == 1 ? 2u : 4u);
}

/* A câmera vai mostrar uma tela nova: registros de 0x20 bytes, um por camada. */
__attribute__((used, visibility("hidden"))) void zvu_tela(const uint8_t *registros, int n)
{
    if (!registros || n <= 0 || __atomic_exchange_n(&trava, 1, __ATOMIC_ACQUIRE))
        return;
    zvu_ajustes_aplicar();
    if ((vez++ & 7) == 0) {
        u32 novo = (u32)zvu_dupla_fase();
        if (aviso && !novo)
            limpar_aviso = LIMPEZAS;
        aviso = novo;
        novo = zvu_temp_graus();
        if (temp && !novo)
            limpar_temp = LIMPEZAS;
        temp = novo;
    }
    if (!zvu_tela_moldura && !desenhada && !limpar_moldura && !aviso && !limpar_aviso &&
        !temp && !limpar_temp)
        goto fim;
    /* Com menu, reprodução ou outro painel aberto, a tela é toda da Sony. */
    if (zvu_painel_aberto())
        goto fim;
    int filme = zvu_modo_filme();
    if (desenhada && (desenhada != zvu_tela_moldura || filme != em_filme)) {
        if (!limpar_moldura)
            limpar_moldura = LIMPEZAS;
    }
    for (int i = 0; i < n && i < 2; i++) {
        Imagem m;
        if (!abrir(registros + i * 0x20, &m))
            continue;
        if (limpar_moldura)
            moldura(&m, desenhada, em_filme, 0);
        else if (zvu_tela_moldura)
            moldura(&m, zvu_tela_moldura, filme, ~0u);
        if (aviso || limpar_aviso)
            desenhar_aviso(&m, aviso);
        if (temp || limpar_temp)
            desenhar_temp(&m, temp);
    }
    if (limpar_moldura) {
        if (!--limpar_moldura)
            desenhada = 0;
    } else {
        desenhada = zvu_tela_moldura;
        em_filme = filme;
    }
    if (!aviso && limpar_aviso)
        limpar_aviso--;
    if (!temp && limpar_temp)
        limpar_temp--;
fim:
    __atomic_store_n(&trava, 0, __ATOMIC_RELEASE);
}

int zvu_tela_instalar(u32 obj)
{
    static const u32 original[2] = { 0x460cb5b0, 0x491cb086 };
    zvu_volta_tela = obj + OBJ_TELA + 9;
    return zvu_desviar(obj + OBJ_TELA, original, zvu_desvio_tela);
}
