/* Imitação da câmera para testar o botão e a aba da dupla exposição em emulação.
 *
 * As bibliotecas falsas têm, nos pontos conferidos, os mesmos primeiros bytes da
 * câmera e depois um salto para funções daqui. Não contém outro código da Sony.
 * O motor também é falso: o verdadeiro é testado em testes/dupla.
 *
 * Uso: im.elf MODO [ram], com MODO: normal | bytes | raw | t (devolução falha) | s (sem mensagens)
 *            | g (muda e grava as escolhas) | j (só mostra as lembradas)
 *            | v (4:2:2) | w (4:2:2, um byte diferente) | x (4:2:2, falha no meio)
 */
#include "../nucleo/tabela_4k422.h"
typedef unsigned char u8;
typedef unsigned int u32;
typedef int i32;

extern int printf(const char *, ...);
extern int open(const char *, int, ...);
extern int ftruncate(int, long);
extern int close(int);
extern int dup2(int, int);
extern long lseek(int, long, int);
extern void *mmap(void *, unsigned, int, int, int, long);
extern unsigned sleep(unsigned);
extern int usleep(unsigned);
extern void exit(int) __attribute__((noreturn));
extern int fflush(void *);

#define OBJ 0x50000000u
#define VIEW 0x52000000u
#define MPR 0x54000000u
#define OSAL 0x56000000u

struct teste { struct { u32 lib, posicao, crc; } imp[32]; u32 n; long (*controle)(u32, u32); long (*carregar)(u32, u32); };
#define T ((struct teste *)0x60000000u)

static u8 *arq;
static void por(u32 va, const u8 *b, u32 n) { while (n--) arq[va++] = *b++; }
#define B(va, ...) do { static const u8 b_[] = {__VA_ARGS__}; por(va, b_, sizeof(b_)); } while (0)
static void w(u32 va, u32 v) { *(u32 *)(arq + va) = v; }
static void thumb(u32 va, void *f) /* ldr.w pc, [pc] */
{
    va &= ~1u;
    if (va & 2) { B(va, 0x00,0xbf); va += 2; }
    B(va, 0xdf,0xf8,0x00,0xf0);
    w(va + 4, (u32)f);
}
static void ligacao(u32 va, void *f) { w(va, 0xe51ff004u); w(va + 4, (u32)f); }

static int abrir(const char *nome, u32 tam)
{
    int fd = open(nome, 01102, 0644);
    if (fd < 0 || ftruncate(fd, (long)tam)) exit(20);
    arq = mmap(0, tam, 3, 1, fd, 0);
    if (arq == (void *)-1) exit(21);
    return fd;
}
static u32 crc(const u8 *p, u32 n)
{
    u32 c = ~0u;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xedb88320u & (0u - (c & 1u))); }
    return ~c;
}
static void impressao(u32 lib, const u32 *pos, u32 n)
{
    for (u32 i = 0; i < n; i++) {
        T->imp[T->n].lib = lib; T->imp[T->n].posicao = pos[i];
        T->imp[T->n++].crc = crc(arq + (pos[i] & ~1u), 16);
    }
}

/* ---- câmera falsa ---- */
static int gravando, ael = 1, menu_aberto, filme, formato, chegou, fotos, popups, redesenhos;
static u32 id_chegou;
static int f_zero(void) { return 0; }
static int f_gravando(void) { return gravando; }
static int f_ler_ael(void) { return ael; }
static int f_mudar_ael(int v) { ael = v; return 0; }
static int f_menu(void) { return menu_aberto; }
static int f_filme(void) { return filme; }
/* A vigia da trava espera a gravação; por isso as threads são de verdade. */
extern int clone(int (*)(void *), void *, int, void *, ...);
static u8 pilhas[4][16384] __attribute__((aligned(16)));
static int vidas;
struct ida { void *(*f)(void *); void *x; };
static int partir(void *p) { struct ida i = *(struct ida *)p; ((struct ida *)p)->f = 0; i.f(i.x); vidas--;
    /* Voltar daqui faria a glibc encerrar o programa inteiro. */
    __asm__ volatile("mov r0, #0\n mov r7, #1\n svc #0" ::: "r0", "r7");
    return 0; }
static int criar(u32 *id, void *a, void *(*f)(void *), void *x)
{
    static u32 n;
    volatile struct ida i = { f, x };
    (void)a;
    *id = 1;
    vidas++;
    clone(partir, pilhas[n++ & 3] + 16384, 0x50f00, (void *)&i);
    while (i.f) sleep(0);
    /* A lixeira usa uma thread curta: espera ela acabar antes de seguir. */
    for (int k = 0; k < 20 && vidas; k++) usleep(10000);
    return 0;
}
static void evento_original(void *g, u32 *ev, int b) { (void)g; (void)b; chegou++; id_chegou = ev[1]; }
static int foto_original(u32 a, u32 b, u32 c, u32 d) { fotos += a == 11 && b == 22 && c && d == 44; return 5; }
static int modelo(int m, u32 g, u32 *l, u32 z) { (void)z; l[0] = m == 15 && g == 22 ? 1 : 2; return 1; }
static const int *ler(u32 *l, u32 chave, u32 tipo)
{
    static int p[5];
    (void)tipo;
    p[4] = l[0] == 1 && chave == 344 ? formato : l[0] == 2 && chave == 358 ? 0 : 99;
    return p;
}

/* ---- mensagens falsas ---- */
static u8 mensagem[64];
static int emprestadas, enviadas, nao_devolve;
static int f_pedir(u32 id, void **m, u32 n, u32 e)
{
    if (id != 0x92026f || n != 64 || e != 1 || emprestadas) return -1;
    for (int i = 0; i < 64; i++) mensagem[i] = 0xee;
    emprestadas++; *m = mensagem; return 0;
}
static int f_enviar(u32 id, void *m)
{
    u8 *b = m;
    if (id != 0x92026f || m != mensagem || b[0] != 1 || b[1] != 1 || b[2] || b[0x1a] != 28 || b[0x1c]) return -1;
    b[0x10] = 694 & 255; b[0x11] = 694 >> 8; enviadas++; return 0;
}
static int f_devolver(u32 id, void *m)
{
    if (nao_devolve || id != 0x92026f || m != mensagem) return -1;
    emprestadas--; return 0;
}

static unsigned short pixels[480][640];
static int telas_mostradas;
static int img_passo(void *b, short *p) { *p = b == pixels ? 1280 : 0; return 0; }
static int img_formato(void *b, int *f) { *f = b == pixels; return 0; }
static int img_memoria(void *b, void **p) { *p = b; return 0; }
static void mostrar(void *r, int n) { telas_mostradas += r && n == 1; }
static int tela(int vezes) /* pontos acesos depois de tantas atualizações */
{
    static u32 r[8];
    int n = 0;
    r[1] = 640u << 16 | 480; r[7] = (u32)pixels;
    while (vezes--) ((void (*)(void *, int))(OBJ + 0x6fb28d))(r, 1);
    for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) n += pixels[y][x] == 0xffff;
    return n;
}

/* ---- vídeo falso ---- */
static u8 *memoria;
static u32 recebido[23];
static int f_param(void *a, const u32 *p) { for (int i = 0; i < 23; i++) recebido[i] = p[i]; return a == recebido ? 5 : 0; }
static void montar_memoria(void)
{
    static const u32 cab[3] = { 0xea00000a, 0x4c49524f, 4 };
    int fd = abrir("/dev/mem", 0x43bc000);
    memoria = arq;
    por(0x35c6000, (const u8 *)cab, 12); w(0x35c60b8, 0x64560700); w(0x35c60bc, 0xd7a20);
    for (int i = 0; i < N_422; i++) por(tabela_422[i].pa, tabela_422[i].antes, tabela_422[i].n);
    for (int i = 0; i < N_4K422; i++) por(tabela_4k422[i].pa, tabela_4k422[i].antes, tabela_4k422[i].n);
    close(fd);
}
static int pontos(int novo) /* quantos pontos têm exatamente estes bytes */
{
    int certos = 0;
    for (int i = 0; i < N_422; i++) {
        const u8 *b = novo ? tabela_422[i].novo : tabela_422[i].antes;
        int ok = 1;
        for (u32 k = 0; k < tabela_422[i].n; k++) ok &= memoria[tabela_422[i].pa + k] == b[k];
        certos += ok;
    }
    return certos;
}
static int pontos4k(int novo)
{
    int certos = 0;
    for (int i = 0; i < N_4K422; i++) {
        int ok = 1;
        for (u32 k = 0; k < tabela_4k422[i].n; k++)
            ok &= memoria[tabela_4k422[i].pa + k] == (novo ? tabela_4k422[i].novo : tabela_4k422[i].antes)[k];
        certos += ok;
    }
    return certos;
}
static void param(u32 modo, u32 l, u32 a)
{
    u32 p[23];
    for (u32 i = 0; i < 23; i++) p[i] = 100 + i;
    p[0] = modo; p[4] = l; p[5] = a;
    int r = ((int (*)(void *, u32 *))(MPR + 0x6376d9))(recebido, p);
    printf(" %d:%d,%d,%d,%d", r, recebido[0], recebido[4], recebido[5], recebido[22]);
}

typedef struct Item { void **vt; struct Item **filhos; i32 n; void *props; struct Item *pai;
                      u32 nivel; i32 escolhido; u32 ordem, serie, estado; } Item;
static u8 menu[0x19000] __attribute__((aligned(8)));
static void *tabela[72];
static Item raiz, abas[6], *lista[6];
static const char *valores[6], *nomes[6], *titulo = "";
static void texto(u32 onde, const char *s)
{
    u32 v = onde - (u32)menu;
    if (v == 0x5470) titulo = s;
    for (u32 i = 0; i < 6; i++) {
        if (v == 0x9350 + i * 0x1118 + 0x7c8) nomes[i] = s;
        if (v == 0x9350 + i * 0x1118 + 0xb60) valores[i] = s;
    }
}
static int popup(void *m, void *i) { (void)i; popups += m == menu; return 9; }
static void desenhar(void *m, u32 f) { redesenhos += m == menu && f == 3; }

/* ---- motor falso ---- */
static u32 estado, programa, modo, continua, cargas;
static long controle(u32 cmd, u32 arg)
{
    if (!cargas) return -9;
    switch (cmd) {
    case 0: return (long)(estado | modo << 4 | continua << 8);
    case 1: if (!programa) return -8; estado = 1; return 0;
    case 2: estado = 0; return 0;
    case 3: modo = arg; return 0;
    case 4: continua = arg; return 0;
    case 6: programa = *(u32 *)arg == 0x5a5a5a5a; return programa ? 0 : -8;
    }
    return -22;
}
static long carregar(u32 p, u32 n) { if (*(u32 *)p != 0x464c457fu || n < 100) return -8; cargas++; return 0; }

/* Tabela de nomes mínima, para a busca de função pelo nome. */
static void tabela_de_nomes(u32 va, const char (*nomes_f)[72], void **alvos, u32 n)
{
    w(0, 0x464c457f); w(28, 52); w(44, 1);
    w(52, 2); w(60, 0x1000);
    w(0x1000, 5); w(0x1004, 0x3000); w(0x1008, 6); w(0x100c, va + 0x2000);
    por(0x3000, (const u8 *)nomes_f, 72 * n);
    w(0x3000 - 16, 0);
    for (u32 i = 0; i < n; i++) {
        w(0x2010 + 16 * i, 72 * i); w(0x2014 + 16 * i, 0x4001 + 16 * i); w(0x201c + 16 * i, 0x00010012);
        thumb(0x4000 + 16 * i, alvos[i]);
    }
}

static void montar(int estragar, int sem_mensagens)
{
    static const u32 o[] = { 0x8a1794, 0x10c7c8, 0x10a1b4, 0x11573f, 0x69ce05, 0x69ce65, 0x69cef5 };
    static const u32 v[] = { 0x18c780, 0x1893c0, 0x18c020, 0x18b880, 0x18eab4, 0x18b88c, 0x685597, 0x4421d7,
        0x590bb5, 0x591371, 0x59140d, 0x591461, 0x591675, 0x592115, 0x592145, 0x592aa1 };
    static const u32 m[] = { 0x8a5acc, 0x6376d8 };
    if (mmap((void *)T, 0x1000, 3, 0x32, -1, 0) != (void *)T) exit(22);
    T->controle = controle; T->carregar = carregar;

    int f1 = abrir("/usr/lib/libObj.so", 0x8a2000);
    B(0x8a1794, 0x2d,0xe9,0xf0,0x41,0x84,0xb0,0x04,0x46, 0x04,0xb0,0x00,0xbf,0xbd,0xe8,0xf0,0x41);
    thumb(0x8a17a4, evento_original);
    ligacao(0x10c7c8, criar); ligacao(0x10a1b4, f_zero); thumb(0x11573f, texto);
    thumb(0x69ce05, img_passo); thumb(0x69ce65, img_formato); thumb(0x69cef5, img_memoria);
    /* Depois do ponto: desfaz a pilha, repõe r1 e segue para mostrar(). */
    B(0x6fb28c, 0xb0,0xb5,0x0c,0x46,0x86,0xb0,0x1c,0x49, 0x21,0x46,0x06,0xb0,0xbd,0xe8,0xb0,0x40);
    thumb(0x6fb29c, mostrar);
    impressao(0, o, 7);

    int f2 = abrir("/usr/lib/viewUnified2.so", 0xa8c000);
    ligacao(v[0], f_filme); ligacao(v[1], f_zero); ligacao(v[2], f_zero); ligacao(v[3], f_zero); ligacao(v[4], ler);
    w(v[5], 0x46c04778u); ligacao(v[5] + 4, modelo);
    for (u32 i = 6; i < 16; i++) thumb(v[i], i == 8 ? f_menu : f_zero);
    B(0x861ee4, 0xb0,0xb5,0x00,0xbf, 0x04,0x46,0x00,0xaf,0x51,0xb1,0x00,0xf5,0xc2,0x33,0x03,0xf5,0x2b,0x73,0x19,0x60,
      0xb0,0xbd);
    B(0x861f04, 0xb0,0xbd);
    B(0x86292c, 0x00,0xf5,0xc2,0x33,0x03,0xf5,0x2c,0x73); thumb(0x862934, popup);
    B(0x8629f8, 0x00,0xf5,0xc2,0x33,0x03,0xf5,0x2a,0x73); thumb(0x862a00, desenhar);
    B(0xa8afd8, 0x44,0xcb,0x05,0x02);
    static const char nomes_f[5][72] = { "_ZN24CmnViewModelWrpCameraAel6setAelEi", "_ZN18WrapperSettingUtilC1Ev",
        "_ZN18WrapperSettingUtilD1Ev", "_ZN18WrapperSettingUtil16isMovieRecordingEP15ViewBaseProduct",
        "_ZN24CmnViewModelWrpCameraAel6getAelEv" };
    void *alvos[5] = { f_mudar_ael, f_zero, f_zero, f_gravando, f_ler_ael };
    tabela_de_nomes(VIEW, nomes_f, alvos, 5);
    impressao(1, v, 16);
    if (estragar) arq[0x592aa0] ^= 1;

    int f3 = abrir("/usr/lib/libmpr.so", 0x8a6000);
    B(0x8a5acc, 0xb0,0xb5,0x82,0xb0,0x00,0xaf,0x04,0x46, 0x02,0xb0,0x00,0xbf,0xbd,0xe8,0xb0,0x40);
    thumb(0x8a5adc, foto_original);
    /* Depois do ponto: exige o texto certo em r0, repõe os registradores e segue. */
    B(0x6376d8, 0xf8,0xb5,0x04,0x46,0x00,0xaf,0x9a,0x48, 0x5a,0x28,0x00,0xd0,0x00,0x24,0x20,0x46, 0xbd,0xe8,0xf8,0x40);
    thumb(0x6376ec, f_param); w(0x637948, 0x5a);
    impressao(2, m, 2);

    /* Antes das outras, como na câmera: quem usa a tela depende dela. */
    if (!sem_mensagens) {
        static const char nomes_m[3][72] = { "osal_valloc_msg_wait", "osal_snd_sync_msg", "osal_free_msg" };
        void *alvos_m[3] = { f_pedir, f_enviar, f_devolver };
        int f4 = abrir("/usr/lib/libosal_uipc.so", 0x5000);
        tabela_de_nomes(OSAL, nomes_m, alvos_m, 3);
        if (mmap((void *)OSAL, 0x5000, 5, 0x12, f4, 0) != (void *)OSAL) exit(24);
        close(f4);
    }
    if (mmap((void *)MPR, 0x8a6000, 5, 0x12, f3, 0) != (void *)MPR ||
        mmap((void *)VIEW, 0xa8c000, 5, 0x12, f2, 0) != (void *)VIEW ||
        mmap((void *)OBJ, 0x8a2000, 5, 0x12, f1, 0) != (void *)OBJ) exit(23);
    close(f1); close(f2); close(f3);
}

static int apertar(u32 id) /* devolve o que chegou à câmera: aperto e soltura */
{
    int n = 0;
    for (u32 borda = 2; borda; borda--) {
        u32 ev[4] = { 0, id | borda, 0, 0 };
        ((void (*)(void *, u32 *, int))(OBJ + 0x8a1795))(0, ev, 1);
        n = n * 10 + (id_chegou == (id | borda));
    }
    return n;
}
static int foto(void)
{
    static u8 info[256];
    int antes = fotos, fd = open("/tmp/foto", 01102, 0600);
    dup2(fd, 0x7e60);
    int r = ((int (*)(u32, u32, void *, u32))(MPR + 0x8a5acd))(11, 22, info, 44);
    int escrito = (int)lseek(fd, 0, 2);
    close(fd);
    close(0x7e60);
    return r == 5 && fotos == antes + 1 ? escrito : -1;
}
static Item *item(int l)
{
    typedef int (*Filho)(Item *, i32, Item **);
    Item *a = 0, *p = 0, *x = 0;
    ((Filho)raiz.filhos[6]->vt[9])(raiz.filhos[6], l / 6 + 1, &a);
    p = a;
    ((Filho)p->vt[9])(p, l % 6 + 1, &x);
    return x;
}
static int ok(Item *i) { return ((int (*)(void *, Item *))(VIEW + 0x86292d))(menu, i); }

/* Outras threads trabalhando, como na câmera: têm de continuar vivas depois. */
static volatile u32 voltas[3];
static int trabalhar(void *p)
{
    for (volatile u32 *v = p;; usleep(500))
        for (int i = 0; i < 1000; i++) ++*v;
    return 0;
}
static void esperar_carregador(void)
{
    static u8 outras[3][16384] __attribute__((aligned(16)));
    int fd, bem = 0;
    for (int i = 0; i < 3; i++) clone(trabalhar, outras[i] + 16384, 0x50f00, (void *)&voltas[i]);
    printf("pronta\n");
    fflush(0);
    while ((fd = open("/tmp/espera", 0)) >= 0) { close(fd); usleep(20000); }
    u32 antes[3] = { voltas[0], voltas[1], voltas[2] };
    sleep(1);
    for (int i = 0; i < 3; i++) bem += voltas[i] != antes[i];
    printf("threads=%d ", bem);
}

__attribute__((used, noreturn)) void principal(long *sp)
{
    char m = sp[0] > 1 ? ((char **)(sp + 1))[1][0] : 'n';
    nao_devolve = m == 't';
    montar(m == 'b', m == 's');
    if (sp[0] > 2) /* só na RAM: o carregador entra com o programa já ligado */
        esperar_carregador();
    else
        sleep(2);
    formato = m == 'r';

    for (u32 i = 0; i < 72; i++) tabela[i] = (void *)f_zero;
    for (u32 i = 0; i < 6; i++) { abas[i].vt = tabela; lista[i] = &abas[i]; }
    raiz.vt = tabela; raiz.filhos = lista; raiz.n = 6; raiz.escolhido = 7;
    for (int i = 0; i < 2; i++)
        ((void (*)(void *, Item *))(VIEW + 0x861ee5))(menu, &raiz);
    ((void (*)(void *, Item *))(VIEW + 0x861ee5))(menu, 0);
    int certo = *(Item **)(menu + 0x186ac) == &raiz;
    void (*redesenhar)(void *, u32) = (void *)(VIEW + 0x8629f9);
    redesenhar(menu, 3);
    printf("abas=%d raiz=%d redesenho=%d titulo=%s popup=%d", raiz.n, certo, redesenhos, titulo, ok(&abas[0]));

    if (m >= 'v' && m <= 'z') {
        montar_memoria();
        if (m == 'w') memoria[tabela_422[32].pa + 41] ^= 1;
        if (m == 'x') *(volatile u32 *)0x60000f00 = 20;
        if (m == 'y') *(volatile u32 *)0x60000f00 = 5;
        if (m == 'z') memoria[tabela_4k422[8].pa] ^= 1;
        i32 paginas = 0;
        ((int (*)(Item *, i32 *))raiz.filhos[6]->vt[4])(raiz.filhos[6], &paginas);
        raiz.filhos[6]->escolhido = 2;
        redesenhar(menu, 3);
        printf(" paginas=%d %s=%s %s=%s", paginas, nomes[0], valores[0], nomes[1], valores[1]);
        gravando = 1; ok(item(6)); ok(item(7)); printf(" gravando=%s/%s/%d", valores[0], valores[1], pontos(0)); gravando = 0;
        ok(item(7)); printf(" hd=%s/%d/%d", valores[1], pontos(0), pontos(1));
        param(49, 3840, 2160); param(14, 1920, 1080);
        ok(item(6)); printf(" 4k=%s/%d/%d hd=%s/%d", valores[0], pontos4k(0), pontos4k(1), valores[1], pontos(0));
        param(49, 3840, 2160);
        ok(item(6)); printf(" de_novo=%s/%d/%d", valores[0], pontos4k(0), pontos(0));
        printf("\n");
        fflush(0);
        exit(7);
    }
    if (m == 'g' || m == 'j') {
        if (m == 'g') { ok(item(1)); ok(item(2)); ok(item(4)); ok(item(4)); ok(item(5)); sleep(3); }
        tela(20);
        redesenhar(menu, 3);
        printf(" lembra=%s/%s/%s/%s/%s/%s\n", valores[0], valores[1], valores[2], valores[3], valores[4], valores[5]);
        fflush(0);
        exit(7);
    }

    /* Lixeira na tela de foto, com menu aberto, em vídeo; outro botão nunca é tocado. */
    menu_aberto = 1; printf(" menu=%02d", apertar(0x150100e0)); menu_aberto = 0;
    filme = 1; printf(" video=%02d", apertar(0x150100e0)); filme = 0;
    printf(" outro=%02d", apertar(0x150100d0));
    printf(" lixeira=%02d/%d", apertar(0x150100e0), estado);
    printf(" foto=%d", foto());
    printf(" cancela=%02d/%d", apertar(0x150100e0), estado);
    if (raiz.n == 7) {
        printf(" [%s|%s|%s|%s|%s|%s]", nomes[0], nomes[1], nomes[2], nomes[3], nomes[4], nomes[5]);
        int r = ok(item(0)); printf(" liga=%d/%d/%s", r, estado, valores[0]);
        ok(item(1)); printf(" modo=%d/%s", modo, valores[1]);
        ok(item(2)); printf(" repetir=%d/%s", continua, valores[2]);
        ok(item(0)); printf(" desliga=%d/%s", estado, valores[0]);
        ok(item(3)); printf(" trava=%s", valores[3]);
        gravando = 1; usleep(400000); printf("/%d", ael);
        gravando = 0; usleep(400000); printf("%d", ael);
        ael = 2; gravando = 1; usleep(400000); gravando = 0; usleep(400000); printf("/%d", ael); ael = 1;
        gravando = 1; usleep(400000); ok(item(3)); usleep(400000); printf("/%d/%s", ael, valores[3]); gravando = 0;
        printf(" tela=%d", tela(20));
        ok(item(4)); printf(" moldura=%s/%d", valores[4], tela(20));
        printf("/%d,%d", pixels[200][199] == 0 && pixels[200][200] && pixels[200][439] && !pixels[200][440], pixels[427][300] && !pixels[428][300]);
        for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) pixels[y][x] = 0;
        menu_aberto = 1; printf("/%d", tela(20)); menu_aberto = 0;
        tela(20); ok(item(4)); printf("/%d", tela(20));
        filme = 1; printf("/%d", tela(20)); filme = 0; tela(20);
        ok(item(4)); ok(item(4)); ok(item(4)); printf("/%s/%d", valores[4], tela(20));
        apertar(0x150100e0); printf(" aviso=%d", tela(20));
        estado |= estado << 1; printf("/%d", tela(20)); estado &= 1;
        if (estado) apertar(0x150100e0);
        printf("/%d", tela(20));
        ok(item(5)); redesenhar(menu, 3); printf(" temp=%s/%d", valores[5], tela(20));
        ok(item(5)); printf("/%s/%d/%d,%d", valores[5], tela(20), enviadas, emprestadas);
        printf(" mostradas=%d", telas_mostradas);
        raiz.escolhido = 1; titulo = "Sony"; redesenhar(menu, 3); printf(" outra_aba=%s", titulo);
    }
    printf(" cargas=%d popups=%d\n", cargas, popups);
    fflush(0);
    exit(7);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__("mov r0, sp\n bic sp, sp, #7\n mov lr, #0\n b principal\n");
}
