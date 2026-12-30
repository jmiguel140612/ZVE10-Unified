/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Liga e desliga a dupla exposição, pela aba do menu (mod_menu.c) ou pelo atalho:
 * fora dos menus e da reprodução, a lixeira arma a função e, de novo, cancela.
 *
 * Na partida só entram o botão e a aba. O módulo de kernel e o desvio na gravação
 * da foto entram na primeira vez que a função é ligada. Uma falha neles reinicia a câmera durante o uso, mas não se repete ao ligar.
 *
 * Os endereços e as condições para armar vêm de dino2048/ZV-E10-Custom-LUT
 * @80c00a6 (sd_update.c e focus_bracket.c). Cada um é conferido antes do uso.
 */
#include <stdint.h>
#include "nucleo.h"
#include "dupla.h"
#include "dupla/de24_abi.h"

typedef uint32_t u32;

enum { L_OBJ = ZVU_L_OBJ, L_VIEW = ZVU_L_VIEW, L_MPR = ZVU_L_MPR, N_LIBS = ZVU_N_LIBS };

/* Posições dentro das bibliotecas. O bit 0 indica código Thumb. */
enum {
    OBJ_EVENTO = 0x008a1794,
    OBJ_THREAD_CRIAR = 0x0010c7c8,
    OBJ_THREAD_SOLTAR = 0x0010a1b4,
    OBJ_TEXTO = 0x0011573f,       /* aba do menu */
    OBJ_IMG_PASSO = 0x0069ce05,   /* mod_tela.c */
    OBJ_IMG_FORMATO = 0x0069ce65,
    OBJ_IMG_MEMORIA = 0x0069cef5,
    VIEW_FILME = 0x0018c780,
    VIEW_SQ = 0x001893c0,
    VIEW_LISTA_CRIAR = 0x0018c020,
    VIEW_LISTA_SOLTAR = 0x0018b880,
    VIEW_LISTA_LER = 0x0018eab4,
    VIEW_MODELO = 0x0018b88c,
    VIEW_INTERVALO = 0x00685597,
    VIEW_SORRISO = 0x004421d7,
    MPR_FOTO = 0x008a5acc,
    MPR_PARAM = 0x006376d8, /* mod_video.c */
};
/* Telas que podem estar abertas; em qualquer uma, a lixeira é da câmera. */
static const u32 telas[] = {
    0x00590bb5, 0x00591371, 0x0059140d, 0x00591461, 0x00591675,
    0x00592115, 0x00592145, 0x00592aa1,
};

enum { TECLA_LIXEIRA = 0x150100e0, SOLTA = 1, APERTA = 2 };

typedef struct { u32 lib, posicao, crc; } ImpressaoLib;

#ifdef ZVU_TESTE
/* Em emulação, o programa de teste preenche esta área antes de carregar. */
struct teste { ImpressaoLib imp[32]; u32 n; long (*controle)(u32, u32); long (*carregar)(u32, u32); };
#define T ((struct teste *)0x60000000u)
#define impressoes_lib (T->imp)
#define N_IMPRESSOES_LIB (T->n)
#else
#include "impressoes_lib.h"
#endif

#define ARQ_KO ZVU_PASTA "zvu_dupla.ko"
#define ARQ_MISTURA ZVU_PASTA "mistura.bin"
#define TAM_KO_MAX 0x20000u
#define TAM_MISTURA 17284u

enum { S_READ = 3, S_WRITE, S_OPEN, S_CLOSE, S_MUNMAP = 91, S_MPROTECT = 125, S_INIT_MODULE = 128,
       S_NANOSLEEP = 162, S_MMAP2 = 192, S_CACHEFLUSH = 0xf0002 };
#define P(x) ((long)(x))

/* Ocultas também aqui: senão o endereço viria de uma tabela do carregador. */
#pragma GCC visibility push(hidden)
extern void zvu_desvio_evento(void);
extern void zvu_desvio_foto(void);
#pragma GCC visibility pop
__attribute__((visibility("hidden"))) u32 zvu_volta_evento, zvu_volta_foto;

static u32 base[N_LIBS];
static u32 engolindo, ocupado, foto_desviada, carregado;

static u32 crc32_de(const uint8_t *p, u32 n)
{
    u32 c = ~0u;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static int termina_em(const char *s, long n, const char *fim)
{
    long k = 0;
    while (fim[k])
        k++;
    if (n < k)
        return 0;
    for (long i = 0; i < k; i++)
        if (s[n - k + i] != fim[i])
            return 0;
    return 1;
}

static u32 hex(const char **s)
{
    u32 v = 0;
    for (;; (*s)++) {
        char c = **s;
        if (c >= '0' && c <= '9')
            v = v << 4 | (u32)(c - '0');
        else if (c >= 'a' && c <= 'f')
            v = v << 4 | (u32)(c - 'a' + 10);
        else
            return v;
    }
}

/* "inicio-fim r-xp posição ..." com posição 0: começo do código da biblioteca. */
static void linha_do_mapa(const char *s, long n)
{
    static const char nomes[N_LIBS][32] = {
        "/usr/lib/libObj.so", "/usr/lib/viewUnified2.so", "/usr/lib/libmpr.so",
        "/usr/lib/libosal_uipc.so" /* só procurada pelo nome das funções */ };
    for (int i = 0; i < N_LIBS; i++) {
        if (base[i] || !termina_em(s, n, nomes[i]))
            continue;
        const char *p = s;
        u32 inicio = hex(&p);
        if (*p++ != '-')
            return;
        hex(&p);
        if (p[0] != ' ' || p[1] != 'r' || p[3] != 'x')
            return;
        p += 6;
        if (hex(&p) == 0)
            base[i] = inicio;
        return;
    }
}

static void procurar_bibliotecas(void)
{
    char buf[512], linha[200];
    long n, k = 0;
    long fd = zvu_sys(S_OPEN, P("/proc/self/maps"), 0, 0, 0);
    if (fd < 0)
        return;
    while ((n = zvu_sys(S_READ, fd, P(buf), sizeof(buf), 0)) > 0)
        for (long i = 0; i < n; i++) {
            if (buf[i] != '\n') {
                if (k < (long)sizeof(linha) - 1)
                    linha[k++] = buf[i];
                continue;
            }
            linha[k] = 0;
            linha_do_mapa(linha, k);
            k = 0;
        }
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
}

/* Todos os pontos daquela biblioteca precisam ter os bytes do backup analisado. */
static int confere(u32 lib)
{
    u32 vistos = 0;
    for (u32 i = 0; i < N_IMPRESSOES_LIB; i++) {
        if (impressoes_lib[i].lib != lib || !impressoes_lib[i].crc)
            continue;
        const uint8_t *p = (const uint8_t *)(uintptr_t)(base[lib] + (impressoes_lib[i].posicao & ~1u));
        if (crc32_de(p, 16) != impressoes_lib[i].crc)
            return 0;
        vistos++;
    }
    static const u32 total[N_LIBS] = { 7, 8 + sizeof(telas) / sizeof(telas[0]), 2 };
    return vistos == total[lib];
}

int zvu_iguais(u32 onde, const u32 *original, u32 n)
{
    for (u32 i = 0; i < n; i++)
        if (((volatile u32 *)(uintptr_t)onde)[i] != original[i])
            return 0;
    return 1;
}

int zvu_trocar(u32 onde, const u32 *original, const u32 *novo, u32 n)
{
    volatile u32 *p = (volatile u32 *)(uintptr_t)onde;
    if (!zvu_iguais(onde, original, n))
        return 0;
    u32 fim = onde + 4 * n;
    u32 pagina = onde & ~0xfffu, tam = ((fim - 1) & ~0xfffu) - pagina + 0x1000;
    if (zvu_sys(S_MPROTECT, (long)pagina, (long)tam, 7, 0) != 0)
        return 0;
    if (n == 2) {
        /* Uma instrução só, para encurtar a janela em que outra thread veria
         * o desvio pela metade. O processador não garante que ela seja zero. */
        register u32 a __asm__("r2") = novo[0], b __asm__("r3") = novo[1];
        __asm__ volatile("stm %0, {%1, %2}" :: "r"(p), "r"(a), "r"(b) : "memory");
    } else {
        for (u32 i = 0; i < n; i++)
            p[i] = novo[i];
    }
    zvu_sys(S_CACHEFLUSH, (long)onde, (long)fim, 0, 0);
    zvu_sys(S_MPROTECT, (long)pagina, (long)tam, 5, 0);
    return 1;
}

static int mesmo_nome(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

u32 zvu_simbolo(u32 lib, const char *nome)
{
    const u32 b = base[lib];
    const uint8_t *elf = (const uint8_t *)(uintptr_t)b;
    if (!b || *(const u32 *)(const void *)elf != 0x464c457fu)
        return 0;
    const u32 *ph = (const u32 *)(uintptr_t)(b + *(const u32 *)(const void *)(elf + 28));
    u32 n = *(const uint16_t *)(const void *)(elf + 44);
    while (n && ph[0] != 2 /* PT_DYNAMIC */)
        ph += 8, n--;
    if (!n)
        return 0;
    u32 tabela = 0, textos = 0, hash = 0;
    for (const u32 *d = (const u32 *)(uintptr_t)(b + ph[2]); d[0]; d += 2) {
        u32 v = d[1] < b ? d[1] + b : d[1]; /* o carregador pode já ter somado a base */
        if (d[0] == 4)
            hash = v;
        else if (d[0] == 5)
            textos = v;
        else if (d[0] == 6)
            tabela = v;
    }
    if (!tabela || !textos)
        return 0;
    /* Sem DT_HASH, a tabela vai até o começo dos textos. */
    u32 total = hash ? ((const u32 *)(uintptr_t)hash)[1] : textos > tabela ? (textos - tabela) / 16 : 0;
    const u32 *s = (const u32 *)(uintptr_t)tabela;
    for (; total--; s += 4)
        if (s[1] && (s[3] & 15u) == 2 /* função */ && s[3] >> 16 && mesmo_nome((const char *)(uintptr_t)(textos + s[0]), nome))
            return b + s[1];
    return 0;
}

/* Troca 8 bytes por "ldr pc, =destino". */
int zvu_desviar(u32 onde, const u32 original[2], void (*destino)(void))
{
    const u32 salto[2] = { 0xf000f8dfu, (u32)(uintptr_t)destino };
    return zvu_trocar(onde, original, salto, 2);
}

u32 zvu_fn(u32 lib, u32 posicao)
{
    u32 a = base[lib] + posicao;
    /* Algumas entradas da tabela de ligação têm um prefixo Thumb de 4 bytes. */
    if (!(posicao & 1u) && *(const u32 *)(uintptr_t)a == 0x46c04778u)
        a += 4;
    return a;
}
static int perguntar(u32 posicao) { return ((int (*)(void))(uintptr_t)zvu_fn(L_VIEW, posicao))(); }

static int ajuste(int modelo, u32 grupo, u32 chave)
{
    volatile u32 zerar[16];
    u32 *lista = (u32 *)zerar;
    int v = -1;
    for (int i = 0; i < 16; i++)
        zerar[i] = 0;
    ((void (*)(u32 *, u32))(uintptr_t)zvu_fn(L_VIEW, VIEW_LISTA_CRIAR))(lista, 0);
    if (((int (*)(int, u32, u32 *, u32))(uintptr_t)zvu_fn(L_VIEW, VIEW_MODELO))(modelo, grupo, lista, 0)) {
        const int *p = ((const int *(*)(u32 *, u32, u32))(uintptr_t)zvu_fn(L_VIEW, VIEW_LISTA_LER))(lista, chave, 1);
        if (p)
            v = p[4];
    }
    ((void (*)(u32 *))(uintptr_t)zvu_fn(L_VIEW, VIEW_LISTA_SOLTAR))(lista);
    return v;
}

u32 zvu_mpr(void)
{
    procurar_bibliotecas();
    return base[L_MPR] && confere(L_MPR) ? base[L_MPR] : 0;
}

/* Só foto JPEG, disparo único. O original aceita não saber; aqui, não saber recusa. */
static int pode_armar(void)
{
    if (perguntar(VIEW_FILME) || perguntar(VIEW_SQ))
        return ZVU_DUPLA_SO_FOTO;
    if (ajuste(15, 22, 344) != 0)
        return ZVU_DUPLA_SO_JPEG;
    if (ajuste(15, 12, 358) != 0)
        return ZVU_DUPLA_SO_UNICA;
    if (perguntar(VIEW_INTERVALO))
        return ZVU_DUPLA_INTERVALO;
    return perguntar(VIEW_SORRISO) > 0 ? ZVU_DUPLA_SORRISO : ZVU_DUPLA_OK;
}

static long controle(u32 cmd, u32 arg)
{
#ifdef ZVU_TESTE
    return T->controle(cmd, arg);
#else
    return zvu_sys(S_WRITE, ZVC_FD_DE24_CTRL, (long)arg, (long)cmd, 0);
#endif
}

/* Lê o arquivo inteiro para memória nova; devolve o tamanho, ou 0. */
static u32 ler_tudo(const char *caminho, u32 max, uint8_t **saida)
{
    long fd = zvu_sys(S_OPEN, P(caminho), 0, 0, 0);
    if (fd < 0)
        return 0;
    long m = zvu_sys6(S_MMAP2, 0, (long)max, 3, 0x22 /* PRIVATE|ANONYMOUS */, -1, 0);
    u32 n = 0;
    if ((unsigned long)m < 0xfffff000ul) {
        long k;
        while (n < max && (k = zvu_sys(S_READ, fd, m + (long)n, (long)(max - n), 0)) > 0)
            n += (u32)k;
        *saida = (uint8_t *)m;
        if (n == max || !n) {
            zvu_sys(S_MUNMAP, m, (long)max, 0, 0);
            n = 0;
        }
    }
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
    return n;
}

static int carregar_motor(void)
{
    uint8_t *ko, *mistura;
    if (carregado)
        return 1;
    if (controle(DE24_CMD_GET_STATE, 0) < 0) {
        u32 n = ler_tudo(ARQ_KO, TAM_KO_MAX, &ko);
        if (!n)
            return 0;
        /* A compilação põe no fim "ZVU1" e a soma de tudo que vem antes. */
        const uint8_t *f = ko + n - 8;
        long rc = -1;
        if (n > 64 && f[0] == 'Z' && f[1] == 'V' && f[2] == 'U' && f[3] == '1' &&
            crc32_de(ko, n - 8) == ((u32)f[4] | (u32)f[5] << 8 | (u32)f[6] << 16 | (u32)f[7] << 24))
#ifdef ZVU_TESTE
            rc = T->carregar((u32)(uintptr_t)ko, n - 8);
#else
            rc = zvu_sys(S_INIT_MODULE, P(ko), (long)(n - 8), P(""), 0);
#endif
        zvu_sys(S_MUNMAP, P(ko), TAM_KO_MAX, 0, 0);
        if (rc != 0)
            return 0;
    }
    u32 n = ler_tudo(ARQ_MISTURA, TAM_MISTURA + 1, &mistura);
    if (!n)
        return 0;
    /* O motor confere o conteúdo; aqui basta o tamanho. */
    int ok = n == TAM_MISTURA && controle(DE24_CMD_PROGRAMA, (u32)(uintptr_t)mistura) >= 0;
    zvu_sys(S_MUNMAP, P(mistura), TAM_MISTURA + 1, 0, 0);
    carregado = (u32)ok;
    return ok;
}

u32 zvu_dupla_modo = DE24_MODE_MEAN, zvu_dupla_continua;

int zvu_dupla_armada(void)
{
    long s = carregado ? controle(DE24_CMD_GET_STATE, 0) : 0;
    return s >= 0 && (s & (long)DE24_ST_ARMED);
}

int zvu_dupla_fase(void)
{
    long s = carregado ? controle(DE24_CMD_GET_STATE, 0) : 0;
    if (s < 0 || !(s & (long)DE24_ST_ARMED))
        return 0;
    return s & (long)DE24_ST_SHOT1 ? 2 : 1;
}

void zvu_dupla_ajustar(void)
{
    if (!carregado)
        return; /* vai junto quando a função for ligada */
    controle(DE24_CMD_SET_MODE, zvu_dupla_modo);
    controle(DE24_CMD_SET_CONT, zvu_dupla_continua);
}

static int alternar(void)
{
    if (carregado) {
        long s = controle(DE24_CMD_GET_STATE, 0);
        if (s < 0)
            return ZVU_DUPLA_ERRO;
        if (s & (long)DE24_ST_REINICIAR)
            return ZVU_DUPLA_REINICIAR;
        if (s & (long)DE24_ST_ARMED)
            return controle(DE24_CMD_CANCEL, 0) < 0 ? ZVU_DUPLA_ERRO : ZVU_DUPLA_OK;
    }
    int motivo = pode_armar();
    if (motivo != ZVU_DUPLA_OK)
        return motivo;
    if (!foto_desviada) {
        static const u32 original[2] = { 0xb082b5b0u, 0x4604af00u };
        procurar_bibliotecas();
        if (!base[L_MPR] || !confere(L_MPR))
            return ZVU_DUPLA_ERRO;
        zvu_volta_foto = base[L_MPR] + MPR_FOTO + 9;
        if (!carregar_motor())
            return ZVU_DUPLA_FALTA;
        if (!zvu_desviar(base[L_MPR] + MPR_FOTO, original, zvu_desvio_foto))
            return ZVU_DUPLA_ERRO;
        foto_desviada = 1;
    }
    zvu_dupla_ajustar();
    return controle(DE24_CMD_START, 0) < 0 ? ZVU_DUPLA_ERRO : ZVU_DUPLA_OK;
}

/* Só uma troca por vez: o menu e o atalho usam threads diferentes. */
int zvu_dupla_alternar(void)
{
    if (__atomic_exchange_n(&ocupado, 1, __ATOMIC_ACQUIRE))
        return ZVU_DUPLA_OK;
    int r = alternar();
    __atomic_store_n(&ocupado, 0, __ATOMIC_RELEASE);
    return r;
}

static void *trabalho(void *nada)
{
    alternar();
    __atomic_store_n(&ocupado, 0, __ATOMIC_RELEASE);
    return nada;
}

int zvu_thread(void *(*funcao)(void *))
{
    u32 id;
    if (((int (*)(u32 *, void *, void *(*)(void *), void *))(uintptr_t)
         zvu_fn(L_OBJ, OBJ_THREAD_CRIAR))(&id, 0, funcao, 0) != 0)
        return 0;
    ((int (*)(u32))(uintptr_t)zvu_fn(L_OBJ, OBJ_THREAD_SOLTAR))(id);
    return 1;
}

int zvu_painel_aberto(void)
{
    for (u32 i = 0; i < sizeof(telas) / sizeof(telas[0]); i++)
        if (perguntar(telas[i]))
            return 1;
    return 0;
}

int zvu_modo_filme(void) { return perguntar(VIEW_FILME) || perguntar(VIEW_SQ); }

/* Chamada pela thread de botões da câmera: precisa ser curta e nunca esperar. */
__attribute__((used, visibility("hidden"))) void zvu_dupla_evento(u32 *evento)
{
    if (!evento || (evento[1] & ~15u) != TECLA_LIXEIRA)
        return;
    u32 borda = evento[1] & 15u;
    if (borda == APERTA) {
        engolindo = 0;
        /* Em vídeo a lixeira continua com a função da Sony. */
        if (zvu_painel_aberto() || zvu_modo_filme())
            return;
        engolindo = 1;
        if (!__atomic_exchange_n(&ocupado, 1, __ATOMIC_ACQUIRE)) {
            /* Thread criada pela câmera, porque alternar() chama funções dela. */
            if (!zvu_thread(trabalho))
                __atomic_store_n(&ocupado, 0, __ATOMIC_RELEASE);
        }
    }
    if (engolindo)
        evento[1] = 0;
    if (borda == SOLTA)
        engolindo = 0;
}

int zvu_dupla_tentar(void)
{
    static const u32 original[2] = { 0x41f0e92du, 0x4604b084u };
    procurar_bibliotecas();
    if (!base[L_OBJ] || !base[L_VIEW])
        return -1;
    if (!confere(L_OBJ) || !confere(L_VIEW))
        return 0;
    zvu_ajustes_ler();
    if (!zvu_tela_instalar(base[L_OBJ]) || !zvu_menu_instalar(base[L_VIEW]))
        return 0;
    zvu_volta_evento = base[L_OBJ] + OBJ_EVENTO + 9;
    return zvu_desviar(base[L_OBJ] + OBJ_EVENTO, original, zvu_desvio_evento);
}

#ifndef ZVU_RAM
/* Espera as duas bibliotecas de tela aparecerem e liga a aba e o botão. */
static void instalar_botao(void)
{
    long pausa[2] = { 0, 100000000 };
    for (int i = 0; i < 600; i++) {
        if (zvu_dupla_tentar() >= 0)
            return;
        zvu_sys(S_NANOSLEEP, P(pausa), 0, 0, 0);
    }
}

void zvu_dupla_iniciar(void)
{
    static unsigned char pilha[8192] __attribute__((aligned(16)));
    zvu_criar_thread(pilha + sizeof(pilha), instalar_botao);
}
#endif
