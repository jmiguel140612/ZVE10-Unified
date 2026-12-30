/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Aba "ZVE10 Unified" no menu da câmera, depois das seis da Sony. OK numa linha
 * troca o valor na hora, sem abrir outra tela.
 *
 * O formato dos itens e os três pontos de entrada vêm de
 * dino2048/ZV-E10-Custom-LUT@80c00a6 (style_menu/payload.c e zvc_boot/sd_update.c).
 * Diferença: os itens ficam na memória da nossa biblioteca, sem usar espaço vazio
 * dentro das bibliotecas da Sony.
 */
#include <stdint.h>
#include "nucleo.h"
#include "dupla.h"

typedef uint32_t u32;
typedef int32_t i32;

/* Item de menu da Sony. */
typedef struct Item {
    void **vtable;
    struct Item **filhos;
    i32 n_filhos;
    void *props;
    struct Item *pai;
    u32 nivel;
    i32 escolhido;
    u32 ordem, serie, estado;
} Item;
_Static_assert(sizeof(void *) != 4 || sizeof(Item) == 0x28, "formato do item");

enum { VIEW_RAIZ = 0x861ee8, VIEW_OK = 0x86292c, VIEW_DESENHO = 0x8629f8,
       OBJ_TEXTO = 0x0011573f };
enum { MENU_RAIZ = 0x186ac, MENU_TITULO = 0x5470, MENU_LINHA = 0x9350, LINHA_PASSO = 0x1118,
       LINHA_NOME = 0x7c8, LINHA_VALOR = 0xb60 };
enum { RES_PERSONALIZADO = 0x0204e0de, RES_DESLIGADO = 0x0204e970 };

enum { L_DUPLA, L_MODO, L_CONTINUA, L_TRAVA, L_MOLDURA, L_TEMP, L_4K, L_HD, N_LINHAS };
enum { POR_PAGINA = 6, N_PAGINAS = (N_LINHAS + POR_PAGINA - 1) / POR_PAGINA };

/* Ocultas também aqui: senão o endereço viria de uma tabela do carregador. */
#pragma GCC visibility push(hidden)
extern void zvu_desvio_raiz(void), zvu_desvio_ok(void), zvu_desvio_desenho(void);
extern void zvu_desenho_original(u32 menu, u32 opcoes);
#pragma GCC visibility pop
__attribute__((visibility("hidden"))) u32 zvu_volta_raiz, zvu_volta_raiz_nula, zvu_volta_ok, zvu_volta_desenho;

#define N_VT 72
static void *vt[N_VT];
static Item aba, paginas[N_PAGINAS], linhas[N_LINHAS], opcao;
static Item *da_aba[N_PAGINAS], *da_pagina[N_LINHAS], *da_linha[2], *da_raiz[7];
static Item *aba6;
static int resultado = ZVU_DUPLA_OK, trava_falhou, temp_falhou, video[3];

static int zero(void) { return 0; }
static int um(void) { return 1; }
static int estrutura(const Item *i) { return i == &aba || (i >= paginas && i < paginas + N_PAGINAS); }
static int nosso(const Item *i) { return estrutura(i) || i == &opcao || (i >= linhas && i < linhas + N_LINHAS); }

static int contar(Item *i, i32 *n) { *n = i->n_filhos; return 1; }
static int filho(Item *i, i32 k, Item **saida)
{
    int ok = k >= 1 && k <= i->n_filhos;
    *saida = ok ? i->filhos[k - 1] : 0;
    return ok;
}
static i32 atual(const Item *i)
{
    return i->escolhido >= 1 && i->escolhido <= i->n_filhos ? i->escolhido : 1;
}
static int filho_atual(Item *i, Item **saida) { return filho(i, atual(i), saida); }
static int indice_atual(Item *i, i32 *n) { *n = atual(i); return 1; }
static int desativado(Item *i, uint8_t *saida) { (void)i; if (saida) *saida = 0; return 0; }

static int prop_int(Item *i, i32 p, i32 *saida)
{
    if (p == 11) { /* 2: linha com valor à direita */
        *saida = i >= linhas && i < linhas + N_LINHAS ? 2 : 0;
        return 1;
    }
    if (p == 12 && !estrutura(i)) {
        *saida = 0;
        return 1;
    }
    if (i == &aba)
        return ((int (*)(Item *, i32, i32 *))aba6->vtable[23])(aba6, p, saida);
    return 0;
}

static int prop_recurso(Item *i, i32 p, u32 *saida)
{
    /* Ícone da aba: o mesmo da sexta, de configurações. */
    if (i == &aba && p >= 29 && p <= 31)
        return ((int (*)(Item *, i32, u32 *))aba6->vtable[32])(aba6, p, saida);
    if (p == 0 || (p == 2 && !estrutura(i))) {
        *saida = i == &opcao ? RES_DESLIGADO : RES_PERSONALIZADO;
        return 1;
    }
    return 0;
}

/* A escolha é feita em zvu_menu_ok; o caminho da Sony não pode gravar nada aqui. */
static void *selecionar_original;
static int selecionar(Item *i)
{
    if (estrutura(i))
        return ((int (*)(Item *))selecionar_original)(i);
    return 1;
}
static void *por_indice_original, *por_serie_original;
static int por_indice(Item *i, i32 k)
{
    if (i >= linhas && i < linhas + N_LINHAS)
        return 1;
    return ((int (*)(Item *, i32))por_indice_original)(i, k);
}
static int por_serie(Item *i, i32 k)
{
    if (i >= linhas && i < linhas + N_LINHAS)
        return 1;
    return ((int (*)(Item *, i32))por_serie_original)(i, k);
}

/* Campo a campo: um modelo pronto conteria ponteiros, que o conferidor proíbe. */
static __attribute__((noinline)) void item(Item *i, Item **f, i32 n, Item *pai, u32 nivel, u32 ordem, u32 estado)
{
    i->vtable = vt;
    i->filhos = f;
    i->n_filhos = n;
    i->props = 0;
    i->pai = pai;
    i->nivel = nivel;
    i->escolhido = 1;
    i->ordem = i->serie = ordem;
    i->estado = estado;
}

static void montar(Item *raiz)
{
    for (int i = 0; i < N_VT; i++)
        vt[i] = i < 65 ? raiz->vtable[i] : (void *)zero;
    selecionar_original = vt[46];
    por_indice_original = vt[47];
    por_serie_original = vt[48];
    vt[4] = (void *)contar;
    vt[9] = (void *)filho;
    vt[10] = (void *)filho_atual;
    vt[12] = (void *)indice_atual;
    vt[23] = (void *)prop_int;
    vt[26] = vt[29] = (void *)zero;
    vt[32] = (void *)prop_recurso;
    vt[35] = (void *)um;
    vt[40] = (void *)desativado;
    vt[46] = (void *)selecionar;
    vt[47] = (void *)por_indice;
    vt[48] = (void *)por_serie;

    item(&aba, da_aba, N_PAGINAS, raiz, 2, 7, 1);
    for (u32 p = 0; p < N_PAGINAS; p++) {
        u32 resto = N_LINHAS - p * POR_PAGINA;
        item(&paginas[p], da_pagina + p * POR_PAGINA, (i32)(resto > POR_PAGINA ? POR_PAGINA : resto), &aba, 3, p + 1, 1);
        da_aba[p] = &paginas[p];
    }
    item(&opcao, 0, 0, &linhas[0], 5, 1, 2);
    da_linha[0] = da_linha[1] = &opcao;
    for (u32 i = 0, p = 0; i < N_LINHAS; i++) {
        if (i == (p + 1) * POR_PAGINA)
            p++;
        item(&linhas[i], da_linha, 2, &paginas[p], 4, i - p * POR_PAGINA + 1, 1);
        da_pagina[i] = &linhas[i];
    }
}

/* O menu recebeu sua árvore de itens: acrescenta a nossa aba. */
__attribute__((used, visibility("hidden"))) void zvu_menu_raiz(u32 menu, Item *raiz)
{
    (void)menu;
    if (!raiz || !raiz->vtable || !raiz->filhos)
        return;
    if (raiz->filhos != da_raiz) {
        if (raiz->n_filhos != 6)
            return; /* outra ferramenta já mudou as abas */
        for (int i = 0; i < 6; i++)
            da_raiz[i] = raiz->filhos[i];
        aba6 = da_raiz[5];
        montar(raiz);
        da_raiz[6] = &aba;
        raiz->filhos = da_raiz;
    }
    aba.pai = raiz;
    raiz->n_filhos = 7;
}

static void escrever(u32 rotulo, const char *texto)
{
    ((void (*)(u32, const char *))(uintptr_t)zvu_fn(ZVU_L_OBJ, OBJ_TEXTO))(rotulo, texto);
}

static const char *valor(int linha)
{
    static const char modos[7][24] = { "Somar", "Média", "Clarear", "Escurecer",
                                       "Tela", "Multiplicar", "Média ponderada" };
    static const char motivos[][28] = {
        [ZVU_DUPLA_OK] = "Desligada", [ZVU_DUPLA_SO_FOTO] = "Use o modo foto",
        [ZVU_DUPLA_SO_JPEG] = "Use só JPEG", [ZVU_DUPLA_SO_UNICA] = "Use disparo único",
        [ZVU_DUPLA_INTERVALO] = "Pare o intervalo", [ZVU_DUPLA_SORRISO] = "Desligue o sorriso",
        [ZVU_DUPLA_FALTA] = "Arquivo ausente", [ZVU_DUPLA_ERRO] = "Não iniciou",
        [ZVU_DUPLA_REINICIAR] = "Reinicie a câmera" };
    if (linha == L_MODO)
        return modos[zvu_dupla_modo];
    if (linha == L_CONTINUA)
        return zvu_dupla_continua ? "Sim" : "Não";
    static const char molduras[5][20] = { "Não", "9:16 Reels", "4:5 Retrato", "1:1 Quadrado", "2.39:1 Cinema" };
    if (linha == L_MOLDURA)
        return molduras[zvu_tela_moldura];
    static const char erros[][20] = {
        [ZVU_VIDEO_OK] = "Não", [ZVU_VIDEO_GRAVANDO] = "Pare a gravação",
        [ZVU_VIDEO_DIFERENTE] = "Indisponível", [ZVU_VIDEO_DESFEITO] = "Falhou, desfeito",
        [ZVU_VIDEO_REINICIAR] = "Reinicie a câmera", [ZVU_VIDEO_BLOQUEADO] = "Bloqueado" };
    if (linha == L_4K || linha == L_HD) {
        int modo = linha == L_4K ? ZVU_VIDEO_4K : ZVU_VIDEO_HD;
        return video[modo] == ZVU_VIDEO_OK && zvu_video_ligado() == modo ? "Sim" : erros[video[modo]];
    }
    if (linha == L_TEMP)
        return temp_falhou || zvu_temp_ligada() < 0 ? "Indisponível" : zvu_temp_ligada() ? "Sim" : "Não";
    if (linha == L_TRAVA)
        return trava_falhou ? "Indisponível" : zvu_trava_ligada() ? "Sim" : "Não";
    return zvu_dupla_armada() ? "Ligada" : motivos[resultado];
}

static u32 rotulo(u32 menu, int linha, u32 qual) { return menu + MENU_LINHA + (u32)linha * LINHA_PASSO + qual; }

__attribute__((used, visibility("hidden"))) void zvu_menu_desenho(u32 menu, u32 opcoes)
{
    static const char nomes[N_LINHAS][24] = { "Dupla exposição", "Modo de mistura", "Repetir sempre",
                                           "Travar exp. no vídeo", "Moldura na tela", "Temperatura na tela", "Vídeo 4K 4:2:2",
                                           "Vídeo HD 4:2:2" };
    Item *raiz = menu ? *(Item **)(uintptr_t)(menu + MENU_RAIZ) : 0;
    int minha = raiz && raiz->filhos == da_raiz;
    if (minha)
        raiz->n_filhos = 7;
    zvu_desenho_original(menu, opcoes);
    if (!minha || raiz->escolhido != 7)
        return;
    escrever(menu + MENU_TITULO, "ZVE10 Unified");
    int p = atual(&aba) - 1;
    for (int i = 0; i < paginas[p].n_filhos; i++) {
        escrever(rotulo(menu, i, LINHA_NOME), nomes[p * POR_PAGINA + i]);
        escrever(rotulo(menu, i, LINHA_VALOR), valor(p * POR_PAGINA + i));
    }
}

/* OK numa linha. Devolve 1 quando a linha é nossa e o toque já foi tratado. */
__attribute__((used, visibility("hidden"))) int zvu_menu_ok(u32 menu, Item *item)
{
    if (!item || !nosso(item))
        return 0;
    if (item < linhas || item >= linhas + N_LINHAS)
        return 0;
    int l = (int)(item - linhas);
    if (l == L_DUPLA) {
        resultado = zvu_dupla_alternar();
    } else if (l == L_MODO) {
        zvu_dupla_modo = zvu_dupla_modo >= 6 ? 0 : zvu_dupla_modo + 1;
        zvu_dupla_ajustar();
    } else if (l == L_TRAVA) {
        trava_falhou = !zvu_trava_alternar();
    } else if (l == L_4K || l == L_HD) {
        u32 modo = l == L_4K ? ZVU_VIDEO_4K : ZVU_VIDEO_HD;
        video[modo] = zvu_video_alternar(modo);
    } else if (l == L_TEMP) {
        temp_falhou = !zvu_temp_alternar();
    } else if (l == L_MOLDURA) {
        zvu_tela_moldura = zvu_tela_moldura >= 4 ? 0 : zvu_tela_moldura + 1;
    } else {
        zvu_dupla_continua = !zvu_dupla_continua;
        zvu_dupla_ajustar();
    }
    if (l != L_DUPLA && l != L_4K && l != L_HD)
        zvu_ajustes_guardar();
    int p = (int)(item->pai - paginas); /* sem divisão, que pediria a libgcc */
    for (int i = 0; i < paginas[p].n_filhos; i++)
        escrever(rotulo(menu, i, LINHA_VALOR), valor(p * POR_PAGINA + i));
    return 1;
}

/* Confere tudo antes de trocar o primeiro byte. */
int zvu_menu_instalar(u32 view)
{
    static const u32 retangulo[2] = { 0x00000215, 0x0042005b }, vazio[2] = { 0, 0 };
    static const u32 fundo6 = 0x020cc146, fundo7 = 0x0205cb44;
    static const u32 raiz[2] = { 0xaf004604, 0xf500b151 }, ok[2] = { 0x33c2f500, 0x732cf503 },
                     desenho[2] = { 0x33c2f500, 0x732af503 };
    /* Chamadas diretas, sem tabela: ponteiros em tabela exigiriam ajustes do carregador. */
    const u32 moldura1 = view + 0xa8b278, moldura2 = view + 0xa8b2f8, fundo = view + 0xa8afd8;
    if (!zvu_iguais(moldura1, vazio, 2) || !zvu_iguais(moldura2, vazio, 2) || !zvu_iguais(fundo, &fundo7, 1) ||
        !zvu_iguais(view + VIEW_RAIZ, raiz, 2) || !zvu_iguais(view + VIEW_OK, ok, 2) ||
        !zvu_iguais(view + VIEW_DESENHO, desenho, 2))
        return 0;
    zvu_volta_raiz = view + 0x861ef9;
    zvu_volta_raiz_nula = view + 0x861f05;
    zvu_volta_ok = view + VIEW_OK + 9;
    zvu_volta_desenho = view + VIEW_DESENHO + 9;
    if (!zvu_trocar(moldura1, vazio, retangulo, 2) || !zvu_trocar(moldura2, vazio, retangulo, 2) ||
        !zvu_trocar(fundo, &fundo7, &fundo6, 1))
        return 0;
    /* A aba só aparece com o desvio da raiz; por isso ele é o último. */
    return zvu_desviar(view + VIEW_OK, ok, zvu_desvio_ok) &&
           zvu_desviar(view + VIEW_DESENHO, desenho, zvu_desvio_desenho) &&
           zvu_desviar(view + VIEW_RAIZ, raiz, zvu_desvio_raiz);
}
