/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Testa o motor de dupla exposição contra um hardware falso, de 32 bits, com
 * AddressSanitizer. Provoca erro, silêncio e resposta atrasada em cada chamada ao
 * hardware e confere o que sobra: a foto nunca fica corrompida, a memória é
 * devolvida e nada devolvido volta a ser usado.
 *
 * Não prova que os endereços, registradores e formatos da câmera estão certos.
 */
#include "../../nucleo/dupla/motor.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define EXIGE(c) do { if (!(c)) { fprintf(stderr, "    linha %d: %s\n", __LINE__, #c); _exit(9); } } while (0)

enum { NADA, ERRO, SILENCIO, ATRASO };
static int alvo = -1, tipo, passo, atingido;
static int visor_quebrado;      /* a redução de imagem falha sempre */
static uint8_t cor_visor = 60;

static int falha(int espera)
{
    if (passo++ != alvo)
        return NADA;
    atingido = 1;
    return espera ? tipo : ERRO;
}

/* ---- memória do sistema de imagem ---- */
static struct { uint32_t tipo, base, tam; int usada; } reg[] = {
    { 0x1df, 0x10000000, 0x03000000, 0 }, { 0x2be, 0x13100000, 0x03000000, 0 },
    { 0x184, 0x16200000, 0x00360000, 0 }, { 0x158, 0x16600000, 0x00360000, 0 },
    { 0x307, 0, 0x06000000, 0 },
};
#define N_REG (sizeof reg / sizeof *reg)

static void preparar_memoria(void)
{
    for (unsigned i = 0; i < N_REG; i++) {
        int f = MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | (reg[i].base ? MAP_FIXED : 0);
        /* 1 MB a mais, sempre proibido, acusa quem passar do fim. */
        void *p = mmap((void *)(uintptr_t)reg[i].base, reg[i].tam + 0x100000, PROT_NONE, f, -1, 0);
        EXIGE(p != MAP_FAILED);
        reg[i].base = (uint32_t)(uintptr_t)p;
    }
}
static int em_uso(uint32_t pa, uint32_t n)
{
    for (unsigned i = 0; i < N_REG; i++)
        if (reg[i].usada && pa >= reg[i].base && pa + n <= reg[i].base + reg[i].tam)
            return 1;
    return 0;
}
int sim_dmm_alloc(uint32_t t, uint32_t f, uint32_t e, void *s, uint32_t a)
{
    (void)f; (void)e; (void)a;
    if (falha(0)) return 1;
    for (unsigned i = 0; i < N_REG; i++)
        if (reg[i].tipo == t && !reg[i].usada && reg[i].tam) {
            reg[i].usada = 1;
            EXIGE(!mprotect((void *)(uintptr_t)reg[i].base, reg[i].tam, PROT_READ | PROT_WRITE));
            *(uint16_t *)((uint8_t *)s + 4) = (uint16_t)i;
            return 0;
        }
    return 1;
}
int sim_dmm_open(uint32_t h, uint32_t a, uint32_t b, void *s, uint32_t c)
{
    (void)a; (void)b; (void)c;
    if (falha(0)) return 1;
    *(uint32_t *)((uint8_t *)s + 0x10) = reg[h].base;
    *(uint32_t *)((uint8_t *)s + 0x14) = reg[h].tam;
    return 0;
}
int sim_dmm_close(uint32_t h, uint32_t a) { (void)a; EXIGE(h < N_REG && reg[h].usada); return 0; }
int sim_dmm_free(uint32_t h, uint32_t f, uint32_t a)
{
    (void)f; (void)a;
    EXIGE(h < N_REG && reg[h].usada);
    reg[h].usada = 0;
    EXIGE(!mprotect((void *)(uintptr_t)reg[h].base, reg[h].tam, PROT_NONE));
    return 0;
}
uint32_t sim_conv(uint32_t pa, uint32_t a, uint32_t b) { (void)a; (void)b; return pa; }

/* ---- respostas atrasadas ---- */
static void (*tarde_fn)(void);
static uint8_t tarde_req[0xd0];
static void *tarde_cb;
static uint32_t tarde_uid;
static void atrasados(void) { void (*f)(void) = tarde_fn; tarde_fn = 0; if (f) f(); }

int sim_tslp_tsk(uint32_t t) { (void)t; return 0; }
int sim_wup_tsk(int t) { EXIGE(t == 7); return 0; }
int sim_get_tid(int *t) { *t = 7; return 0; }

static uint32_t msg_mem[8];
int sim_alloc_msg(uint32_t m, uint32_t **p, uint32_t n, uint32_t o)
{
    (void)m; (void)n; (void)o;
    if (falha(0)) return 1;
    *p = msg_mem + 2;
    return 0;
}
int sim_send_msg(uint32_t m, uint32_t *p)
{
    (void)m;
    void (*f)(void) = (void (*)(void))(uintptr_t)p[0];
    switch (falha(1)) {
    case ERRO: return 1;
    case SILENCIO: return 0;
    case ATRASO: tarde_fn = f; return 0;
    }
    f();
    return 0;
}

/* ---- redução de imagem ---- */
static void reduzir(const uint8_t *r, void *cb)
{
    uint32_t de = *(uint32_t *)(r + 0x08), para = *(uint32_t *)(r + 0x60);
    uint32_t n = *(uint16_t *)(r + 0x80) * 2u * *(uint16_t *)(r + 0x82);
    EXIGE(em_uso(para, n));
    memset((void *)(uintptr_t)para, em_uso(de, 1) ? *(uint8_t *)(uintptr_t)de : cor_visor, n);
    ((void (*)(uint32_t, int))cb)(1, 0);
}
static void reduzir_tarde(void) { reduzir(tarde_req, tarde_cb); }
int sim_resize(void *r, void *cb, uint32_t *seq)
{
    *seq = 1;
    if (visor_quebrado) return 1;
    switch (falha(1)) {
    case ERRO: return 1;
    case SILENCIO: return 0;
    case ATRASO: memcpy(tarde_req, r, sizeof tarde_req); tarde_cb = cb; tarde_fn = reduzir_tarde; return 0;
    }
    reduzir(r, cb);
    return 0;
}

/* ---- misturador ---- */
volatile uint32_t sim_mmio[128];
static uint32_t sa_param;
static uint8_t uniforme(uint32_t pa, uint32_t n)
{
    const uint8_t *p = (const uint8_t *)(uintptr_t)pa;
    /* No visor, a altura é arredondada para 16: as últimas linhas são sobra, fora da tela. */
    uint32_t fim = n <= LV_RING_STRIDE ? n - n / 32 : n;
    EXIGE(em_uso(pa, n) && p[0] == p[n / 2] && p[0] == p[fim - 1]);
    return p[0];
}
static uint8_t mistura(uint8_t a, uint8_t b, uint32_t modo)
{
    return modo == DE24_MODE_MEAN ? (uint8_t)((a + b) / 2) : modo == DE24_MODE_LIGHTEN ? (a > b ? a : b) : 1;
}
void sim_sa_modo(int c, uint32_t v) { (void)c; (void)v; }
void sim_sa_config(int c, uint32_t v) { (void)c; (void)v; }
void sim_sa_base(int c, uint32_t v) { (void)c; (void)v; }
void sim_sa_programa(int c, uint32_t v) { (void)c; (void)v; }
void sim_sa_ligar(int c, uint32_t v) { (void)c; if (!v) sim_mmio[64] = 0; }
void sim_sa_caixa(int c, uint32_t i, uint32_t v) { (void)c; if (!i) sa_param = v; }
void sim_sa_rodar(int c, uint32_t v)
{
    (void)c;
    if (!v) return;
    switch (falha(1)) {
    case ERRO: sim_mmio[64] = 2; return;
    case SILENCIO: case ATRASO: return;
    }
    De24SAParam p = *(De24SAParam *)(uintptr_t)sa_param;
    uint32_t n = p.width * p.height * 2u;
    uint8_t m = mistura(uniforme(p.input0_axi_addr, n), uniforme(p.input1_axi_addr, n), p.blend_mode);
    EXIGE(em_uso(p.output_axi_addr, n));
    memset((void *)(uintptr_t)p.output_axi_addr, m, n);
    sim_mmio[64] = 1;
}

/* ---- JPEG falso: cabeçalhos reais e uma única cor no lugar da imagem ---- */
static uint32_t jpeg(uint8_t *d, uint32_t tam, uint32_t w, uint32_t h, uint8_t cor, int soi, int exif)
{
    uint8_t *p = d;
    if (soi) { *p++ = 0xff; *p++ = 0xd8; }
    if (exif) { memcpy(p, "\xff\xe1\x00\x20", 4); memset(p + 4, 'E', 30); p += 34; }
    memcpy(p, "\xff\xdb\x00\x84", 4); p += 4;
    for (int i = 0; i < 2; i++) { *p++ = (uint8_t)i; memset(p, 3 + i, 64); p += 64; }
    memcpy(p, "\xff\xc0\x00\x11\x08", 5); p += 5;
    *p++ = (uint8_t)(h >> 8); *p++ = (uint8_t)h; *p++ = (uint8_t)(w >> 8); *p++ = (uint8_t)w;
    memcpy(p, "\x03\x01\x21\x00\x02\x11\x01\x03\x11\x01", 10); p += 10;
    memcpy(p, "\xff\xda\x00\x02", 4); p += 4;
    *p++ = cor;
    uint32_t n = (uint32_t)(p - d);
    EXIGE(tam >= n + 2);
    memset(p, 0x11, tam - n - 2);
    d[tam - 2] = 0xff; d[tam - 1] = 0xd9;
    return tam;
}
/* Cor do JPEG, ou -1 se ele estiver quebrado. Aceita zeros depois do fim. */
static int cor_de(const uint8_t *d, uint32_t n)
{
    while (n > 2 && !d[n - 1]) n--;
    if (n < 40 || d[n - 2] != 0xff || d[n - 1] != 0xd9) return -1;
    for (uint32_t i = 0; i + 5 < n; i++)
        if (d[i] == 0xff && d[i + 1] == 0xda) return d[i + 4];
    return -1;
}
static uint32_t sessao;
static void abrir_tarde(void) { ((void (*)(uint32_t, uint32_t))tarde_cb)(0, tarde_uid); }
static void fechar_tarde(void) { ((void (*)(uint32_t))tarde_cb)(0); }
uint32_t sim_jopen(uint32_t m, void *cb)
{
    (void)m;
    int f = falha(1);
    if (f == ERRO) return 1;
    tarde_uid = ++sessao;
    if (f == ATRASO) { tarde_cb = cb; tarde_fn = abrir_tarde; }
    if (f == NADA) ((void (*)(uint32_t, uint32_t))cb)(0, sessao);
    return 0;
}
uint32_t sim_jclose(uint32_t uid, void *cb)
{
    EXIGE(uid == sessao);
    int f = falha(1);
    if (f == ATRASO) { tarde_cb = cb; tarde_fn = fechar_tarde; }
    if (f == NADA) ((void (*)(uint32_t))cb)(0);
    if (f == ERRO) ((void (*)(uint32_t))cb)(1);
    return 0;
}
void sim_jqtab(uint32_t *q) { q[0] = q[1] = 1; }
uint32_t sim_jana(uint32_t uid, void *p) { (void)p; EXIGE(uid == sessao); return falha(0) ? 1 : 0; }
uint32_t sim_jdec(uint32_t uid, void *v)
{
    uint8_t *p = v;
    EXIGE(uid == sessao);
    if (falha(0)) return 1;
    uint32_t pa = *(uint32_t *)p, n = *(uint32_t *)(p + 8), yuv = *(uint32_t *)(p + 0x8c);
    uint32_t tam = *(uint32_t *)(p + 0x10) * *(uint32_t *)(p + 0x14) * 2u;
    const uint8_t *j = (const uint8_t *)(uintptr_t)pa;
    EXIGE(em_uso(pa, n) && em_uso(yuv, tam) && j[0] == 0xff && j[1] == 0xd8);
    int cor = cor_de(j, n);
    EXIGE(cor >= 0);
    memset((void *)(uintptr_t)yuv, cor, tam);
    return 0;
}
static uint32_t tam_cod = 700000; /* tamanho com qualidade 50 */
uint32_t sim_jenc(uint32_t uid, void *v)
{
    uint8_t *p = v;
    EXIGE(uid == sessao);
    if (falha(0)) return 1;
    uint32_t w = *(uint32_t *)(p + 4), h = *(uint32_t *)(p + 8), ex = *(uint32_t *)(p + 0x9c);
    uint32_t para = *(uint32_t *)(p + 0x90), max = *(uint32_t *)(p + 0x94);
    float q;
    memcpy(&q, p + 0x11c, 4);
    uint32_t n = (uint32_t)((float)(w == 160 ? 1500u : w == 1616 ? 90000u : tam_cod) * q / 50.f);
    uint8_t cor = uniforme(*(uint32_t *)p, w * h * 2u);
    EXIGE(em_uso(para, max) && n + ex <= max);
    *(uint32_t *)(p + 0x14c) = jpeg((uint8_t *)(uintptr_t)para + ex, n, w, h, cor, 0, 0);
    return 0;
}

/* ---- kernel ---- */
static int alocados;
static void *k_vmalloc(unsigned long n) { if (falha(0)) return 0; alocados++; return malloc(n); }
static void k_vfree(const void *p) { alocados--; free((void *)p); }
static void *k_dalloc(void *d, uint32_t n, uint32_t *pa, uint32_t g)
{
    (void)d; (void)g;
    if (falha(0)) return 0;
    void *p = malloc(n);
    alocados++;
    *pa = (uint32_t)(uintptr_t)p;
    return p;
}
static void k_dfree(void *d, uint32_t n, void *p, uint32_t pa) { (void)d; (void)n; (void)pa; alocados--; free(p); }
static void k_dorme(unsigned int n) { (void)n; }
static void k_dorme2(unsigned long a, unsigned long b) { (void)a; (void)b; }
static int administrador = 1;
static int k_capable(int c) { return c == 21 && administrador; }
static unsigned long k_copia(void *d, const void *s, unsigned long n)
{
    if (falha(0)) return n;
    memcpy(d, s, n);
    return 0;
}
unsigned long kallsyms_lookup_name(const char *n)
{
    static const struct { const char *n; void *f; } t[] = {
        { "dma_alloc_coherent", k_dalloc }, { "dma_free_coherent", k_dfree }, { "vmalloc", k_vmalloc },
        { "vfree", k_vfree }, { "memcpy", memcpy }, { "msleep", k_dorme }, { "usleep_range", k_dorme2 },
        { "capable", k_capable }, { "arm_copy_from_user", k_copia }, { "arm_copy_to_user", k_copia },
    };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
        if (!strcmp(t[i].n, n)) return (unsigned long)(uintptr_t)t[i].f;
    return 0;
}

/* ---- visor ---- */
static uint32_t vtab[16], vph[4];
static uint32_t vtab_fabrica;
static struct { uint32_t pa; uint16_t w, h; int cor; } mostrado;
static uint32_t atualizar(void *self, void *v, uint32_t f)
{
    (void)f;
    uint8_t *b = v;
    EXIGE(self == vph);
    mostrado.pa = *(uint32_t *)b;
    mostrado.w = *(uint16_t *)(b + 4);
    mostrado.h = *(uint16_t *)(b + 6);
    mostrado.cor = em_uso(mostrado.pa, 1) ? *(uint8_t *)(uintptr_t)mostrado.pa : -1;
    return 5;
}
uint32_t *sim_get_vph(void) { return vph; }
#define DDR 0x18000000u
#define SRAM 0xfe100000u
static void quadro_de(uint32_t pa, uint16_t w)
{
    uint8_t b[0x90] __attribute__((aligned(4))) = { 0 }, antes[0x90];
    *(uint32_t *)b = pa;
    *(uint16_t *)(b + 4) = w; *(uint16_t *)(b + 6) = 480;
    *(uint16_t *)(b + 0xc) = 640; *(uint16_t *)(b + 0xe) = 428;
    *(uint32_t *)(b + 0x20) = 1; *(uint32_t *)(b + 0x4c) = 1;
    memcpy(antes, b, sizeof b);
    uint32_t *t = (uint32_t *)(uintptr_t)vph[0];
    EXIGE(((uint32_t (*)(void *, void *, uint32_t))(uintptr_t)t[0])(vph, b, 0) == 5);
    EXIGE(!memcmp(antes, b, sizeof b)); /* o quadro da câmera volta como estava */
}
static void quadro(uint32_t pa) { quadro_de(pa, 640); }

/* ---- roteiro ---- */
uint32_t sim_programa_crc;
Impressao impressoes[2];
static uint8_t programa[SA_PROGRAMA_LEN], codigo[64];

static long ctrl(uint32_t cmd, uint32_t arg)
{
    return zvu_dupla_dispatch(ZVC_FD_DE24_CTRL, (void *)(uintptr_t)arg, cmd);
}
typedef struct { uint8_t info[0x100]; uint8_t *b[3]; uint32_t n[3]; uint8_t *orig[3]; } Foto;
static const uint32_t pos_info[3] = { 0x98, 0xb8, 0xa8 }; /* principal, prévia, miniatura */

static Foto foto(uint32_t w, uint32_t h, uint8_t cor, int soi, uint32_t tam)
{
    Foto f = { .n = { tam, 100000, 4000 } };
    const uint32_t dim[3][2] = { { w, h }, { 1616, 1080 }, { 160, 120 } };
    for (int i = 0; i < 3; i++) {
        f.b[i] = malloc(f.n[i]);
        f.orig[i] = malloc(f.n[i]);
        jpeg(f.b[i], f.n[i], dim[i][0], dim[i][1], cor, i == 2 ? 1 : soi, 1);
        memcpy(f.orig[i], f.b[i], f.n[i]);
        *(uint32_t *)(f.info + pos_info[i]) = (uint32_t)(uintptr_t)f.b[i];
        *(uint32_t *)(f.info + pos_info[i] + 4) = f.n[i];
    }
    return f;
}
static uint32_t tam_de(Foto *f, int i) { return *(uint32_t *)(f->info + pos_info[i] + 4); }
static int intacta(Foto *f, int i) { return tam_de(f, i) == f->n[i] && !memcmp(f->b[i], f->orig[i], f->n[i]); }
static long disparar(Foto *f) { return zvu_dupla_dispatch(ZVC_FD_DE24_HOOK, f->info, 0x100); }
static void soltar(Foto *f) { for (int i = 0; i < 3; i++) { free(f->b[i]); free(f->orig[i]); } }

typedef struct { const char *nome; uint32_t w, h; int soi, um_bloco, visor_pequeno, tarde_depois; } Caso;

static void sem_restos(void)
{
    for (unsigned i = 0; i < N_REG; i++) EXIGE(!reg[i].usada);
    EXIGE(alocados == 0 && vph[0] == vtab_fabrica);
    quadro(DDR);
    EXIGE(mostrado.pa == DDR && mostrado.w == 640 && mostrado.h == 480);
}

/* Uma dupla exposição completa. Devolve 1 se a mistura foi salva. */
static int sessao_completa(const Caso *c, int *fantasma)
{
    *fantasma = 0;
    if (ctrl(DE24_CMD_START, 0) != 0) return 0;
    Foto a = foto(c->w, c->h, 100, c->soi, 900000), b = foto(c->w, c->h, 200, c->soi, 900000);
    disparar(&a);
    for (int i = 0; i < 3; i++) EXIGE(intacta(&a, i));
    /* Sem espaço para decodificar a prévia, o fantasma é capturado do visor. */
    cor_visor = 100;
    quadro(DDR);
    cor_visor = 60;
    quadro(DDR); quadro(SRAM);
    for (int i = 0; i < 40; i++) {
        quadro(i & 8 ? SRAM : DDR);
        if (mostrado.cor == (100 + cor_visor) / 2) *fantasma = 1;
    }
    disparar(&b);
    int salvou = !intacta(&b, 0);
    if (salvou) EXIGE(cor_de(b.b[0], tam_de(&b, 0)) == 150 && tam_de(&b, 0) <= b.n[0]);
    for (int i = 1; i < 3; i++) {
        if (!salvou) EXIGE(intacta(&b, i));
        int cor = cor_de(b.b[i], tam_de(&b, i));
        EXIGE(cor == 200 || (salvou && cor == 150));
    }
    if (salvou && alvo < 0) EXIGE(!intacta(&b, 1) && !intacta(&b, 2));
    soltar(&a); soltar(&b);
    return salvou;
}

static void iniciar(const Caso *c)
{
    if (c->um_bloco) reg[1].tam = 0;
    if (c->visor_pequeno) reg[2].tam = 0x2d0000;
    preparar_memoria();
    vtab[0] = (uint32_t)(uintptr_t)atualizar;
    vph[0] = vtab_fabrica = (uint32_t)(uintptr_t)vtab;
    for (unsigned i = 0; i < SA_PROGRAMA_LEN; i++) programa[i] = (uint8_t)(i * 7);
    sim_programa_crc = crc32_de(programa, SA_PROGRAMA_LEN);
    EXIGE(crc32_de((const uint8_t *)"123456789", 9) == 0xcbf43926u);
    for (int i = 0; i < 2; i++) {
        memset(codigo + 32 * i, 'A' + i, 32);
        impressoes[i].endereco = (uint32_t)(uintptr_t)(codigo + 32 * i);
        impressoes[i].crc = crc32_de(codigo + 32 * i, 32);
    }
    zvu_dupla_init();
}
static void carregar_programa(void)
{
    int guarda = alvo;
    alvo = -1;
    EXIGE(ctrl(DE24_CMD_PROGRAMA, (uint32_t)(uintptr_t)programa) == 0);
    alvo = guarda;
    passo = 0;
}

static int *total;
static void com_defeito(const Caso *c)
{
    int fantasma;
    iniciar(c);
    carregar_programa();
    int salvou = sessao_completa(c, &fantasma);
    if (alvo < 0) { EXIGE(salvou && fantasma); *total = passo; }
    else EXIGE(atingido);
    if (!c->tarde_depois) atrasados();
    ctrl(DE24_CMD_CANCEL, 0);
    atrasados();
    ctrl(DE24_CMD_CANCEL, 0);
    if (hw_livre()) sem_restos();
    else EXIGE(alvo >= 0 && tipo != ERRO && (ctrl(DE24_CMD_GET_STATE, 0) & (DE24_ST_REINICIAR | DE24_ST_ARMED)) != DE24_ST_ARMED);
    long st = ctrl(DE24_CMD_GET_STATE, 0);
    if (tipo == ERRO || alvo < 0) EXIGE(!(st & DE24_ST_REINICIAR));
    alvo = -1;
    if (st & DE24_ST_REINICIAR) EXIGE(ctrl(DE24_CMD_START, 0) != 0);
    else if (hw_livre()) {
        EXIGE(sessao_completa(c, &fantasma) && fantasma);
        ctrl(DE24_CMD_CANCEL, 0);
        sem_restos();
    }
}

static void recusas(const Caso *c)
{
    iniciar(c);
    EXIGE(ctrl(DE24_CMD_START, 0) == -8); /* sem programa */
    programa[5] ^= 1;
    EXIGE(ctrl(DE24_CMD_PROGRAMA, (uint32_t)(uintptr_t)programa) == -8);
    EXIGE(ctrl(DE24_CMD_START, 0) == -8);
    programa[5] ^= 1;
    carregar_programa();
    codigo[40] ^= 1; /* um byte diferente numa função interna */
    EXIGE(ctrl(DE24_CMD_START, 0) == -8);
    codigo[40] ^= 1;
    impressoes[1].crc = 0; /* tabela não preenchida */
    EXIGE(ctrl(DE24_CMD_START, 0) == -8);
    impressoes[1].crc = crc32_de(codigo + 32, 32);
    administrador = 0;
    EXIGE(ctrl(DE24_CMD_START, 0) == -1);
    administrador = 1;
    EXIGE(ctrl(DE24_CMD_SET_MODE, 7) == -22 && ctrl(99, 0) == -22);
    EXIGE(vph[0] == vtab_fabrica && !alocados);
    Foto f = foto(1920, 1280, 9, 1, 900000);
    EXIGE(disparar(&f) == 0 && intacta(&f, 0)); /* desarmado não mexe */
    soltar(&f);
}

static void visor_nao_congela(const Caso *c)
{
    iniciar(c);
    carregar_programa();
    EXIGE(ctrl(DE24_CMD_START, 0) == 0);
    Foto a = foto(c->w, c->h, 100, 1, 900000);
    disparar(&a);
    for (int i = 0; i < 20; i++) quadro(SRAM);
    EXIGE(mostrado.pa != SRAM);
    visor_quebrado = 1;
    for (int i = 0; i < 40; i++) quadro(SRAM);
    EXIGE(mostrado.pa == SRAM);
    visor_quebrado = 0;
    ctrl(DE24_CMD_CANCEL, 0);
    /* O mesmo quando a câmera muda para um formato que o motor não trata. */
    EXIGE(ctrl(DE24_CMD_START, 0) == 0);
    disparar(&a);
    for (int i = 0; i < 20; i++) quadro(SRAM);
    for (int i = 0; i < 40; i++) quadro_de(SRAM, 650);
    EXIGE(mostrado.pa == SRAM && mostrado.w == 650);
    ctrl(DE24_CMD_CANCEL, 0);
    soltar(&a);
    sem_restos();
}

static void tamanhos_estranhos(const Caso *c)
{
    static const uint32_t par[][4] = {
        { 1920, 1280, 1280, 1920 }, { 8000, 8000, 8000, 8000 }, { 65535, 65535, 65535, 65535 },
        { 6000, 4500, 6000, 4500 }, { 1920, 16, 1920, 16 }, { 20000, 1000, 20000, 1000 },
    };
    iniciar(c);
    carregar_programa();
    for (unsigned i = 0; i < sizeof par / sizeof *par; i++) {
        Foto a = foto(par[i][0], par[i][1], 100, 1, 900000), b = foto(par[i][2], par[i][3], 200, 1, 900000);
        EXIGE(ctrl(DE24_CMD_START, 0) == 0);
        disparar(&a); disparar(&b);
        for (int k = 0; k < 3; k++) EXIGE(intacta(&a, k) && intacta(&b, k));
        EXIGE(ctrl(DE24_CMD_GET_STATE, 0) & DE24_ST_FALHOU);
        ctrl(DE24_CMD_CANCEL, 0);
        soltar(&a); soltar(&b);
        sem_restos();
    }
}

static void mistura_nao_cabe(const Caso *c)
{
    int f;
    iniciar(c);
    carregar_programa();
    tam_cod = 1200000; /* só cabe reduzindo a qualidade */
    EXIGE(sessao_completa(c, &f));
    tam_cod = 9000000; /* não cabe de jeito nenhum: a foto fica como estava */
    EXIGE(!sessao_completa(c, &f));
    EXIGE(ctrl(DE24_CMD_GET_STATE, 0) & DE24_ST_FALHOU);
    sem_restos();
}

static uint32_t sorte(void)
{
    static uint32_t s = 12345;
    s = s * 1664525u + 1013904223u;
    return s >> 8;
}

static void lixo_no_jpeg(const Caso *c)
{
    (void)c;
    uint8_t base[400], qy[64], qc[64];
    for (int i = 0; i < 300000; i++) {
        uint32_t n = 175 + sorte() % 225;
        jpeg(base, n < 200 ? 200 : n, 1920, 1280, 5, i & 1, 1);
        for (uint32_t k = sorte() % 6; k; k--) {
            uint32_t onde = sorte() % n;
            base[onde] = (uint8_t)(k & 1 ? 0xff : sorte());
        }
        uint32_t t = sorte() % n + 1, w = 0, h = 0, e = 0;
        int soi, q;
        uint8_t *p = malloc(t);
        memcpy(p, base, t);
        if (!parse_jpeg_info(p, t, &w, &h, &e, &soi, qy, qc, &q)) EXIGE(w && h && e <= t);
        free(p);
    }
}

static int rodar(void (*f)(const Caso *), const Caso *c)
{
    fflush(stdout);
    pid_t p = fork();
    if (!p) { alarm(60); f(c); _exit(0); }
    int st;
    waitpid(p, &st, 0);
    return st == 0;
}

int main(void)
{
    static const Caso casos[] = {
        { "dois blocos", 1920, 1280, 0, 0, 0, 0 },
        { "um bloco, com SOI", 1920, 1280, 1, 1, 0, 1 },
        { "visor mínimo", 1920, 1080, 0, 0, 1, 0 },
        { "24 MP", 6000, 4000, 0, 0, 0, 1 },
        { "24 MP, um bloco", 6000, 4000, 0, 1, 0, 0 },
    };
    static const char *nomes[] = { "", "erro", "silencio", "atraso" };
    int ruins = 0, feitos = 0;
    total = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
#define UM(n, f, c) do { int ok = rodar(f, c); feitos++; ruins += !ok; printf("%s %s\n", ok ? "ok     " : "FALHOU ", n); } while (0)
    UM("recusas", recusas, casos);
    UM("visor não congela", visor_nao_congela, casos);
    UM("tamanhos estranhos", tamanhos_estranhos, casos);
    UM("tamanhos estranhos, um bloco", tamanhos_estranhos, casos + 1);
    UM("mistura maior que a foto", mistura_nao_cabe, casos);
    UM("cabeçalho JPEG corrompido", lixo_no_jpeg, casos);
    for (unsigned k = 0; k < sizeof casos / sizeof *casos; k++) {
        const Caso *c = casos + k;
        *total = 0;
        UM(c->nome, com_defeito, c);
        /* Com 24 MP os mesmos pontos já foram cobertos pelo caso pequeno. */
        if (c->w > 5000 || !*total) continue;
        for (tipo = ERRO; tipo <= ATRASO; tipo++) {
            int antes = ruins;
            for (alvo = 0; alvo < *total; alvo++) {
                feitos++;
                if (!rodar(com_defeito, c)) { ruins++; printf("FALHOU  %s: %s na chamada %d\n", c->nome, nomes[tipo], alvo); }
            }
            printf("%s %s: %s em cada uma de %d chamadas\n", ruins == antes ? "ok     " : "FALHOU ", c->nome, nomes[tipo], *total);
        }
        alvo = -1; tipo = NADA;
    }
    printf("dupla: %d roteiros, %d falha(s)\n", feitos, ruins);
    return ruins != 0;
}
