/* Imitação do menu da câmera para testar o módulo de exposição em emulação.
 *
 * Monta três bibliotecas falsas, com os endereços e as assinaturas que o módulo
 * confere, e uma versão mínima, escrita por nós, da montagem do menu. Não contém
 * código da Sony. Prova a integração e o recuo diante de bytes diferentes; não
 * prova o comportamento na câmera.
 *
 * Uso: im.elf normal | init | menu
 *   init e menu estragam a assinatura correspondente.
 */
#include "../terceiros/zv-e10-mods/zvm.h"

extern int printf(const char *, ...);
extern int open(const char *, int, ...);
extern int ftruncate(int, long);
extern int close(int);
extern void *mmap(void *, unsigned, int, int, int, long);
extern int munmap(void *, unsigned);
extern unsigned sleep(unsigned);
extern void exit(int) __attribute__((noreturn));
extern int fflush(void *);

#define CAUTION 0x50000000u
#define VIEW 0x52000000u
#define VIEW4 0x54000000u
#define SALTO 0x8000u          /* diferença entre memória e arquivo nos dados */
#define C_DADOS 0xf97000u
#define C_FIM 0x1128000u
#define V_DADOS 0xc00000u
#define V_FIM 0xdb6000u
#define V4_FIM 0x250000u
#define SOBRA 0x1000000u       /* nós genéricos, em área livre dos dados */
#define LINHAS 0xc2b644u
#define MENU_CALL 0x5bcbf8u

static u8 *arq;                /* biblioteca sendo montada */
static u32 salto_de;

static u8 *em(u32 va) { return arq + (va >= salto_de ? va - SALTO : va); }
static void bytes(u32 va, const u8 *b, u32 n) { u8 *p = em(va); while (n--) *p++ = *b++; }
static void w(u32 va, u32 v) { *(u32 *)em(va) = v; }
#define B(va, ...) do { static const u8 b_[] = {__VA_ARGS__}; bytes(va, b_, sizeof(b_)); } while (0)

static void no(u32 va, u32 vt, u32 filhos, i32 n, u32 props)
{
    struct Node *x = (void *)em(va);
    x->vtable = (void *)(CAUTION + vt);
    x->children = (void *)filhos;
    x->count = n;
    x->properties = (void *)props;
    x->sort = -1;
    x->state = 1;
}

static int abrir(const char *nome, u32 tam)
{
    int fd = open(nome, 01102, 0644); /* O_RDWR|O_CREAT|O_TRUNC */
    if (fd < 0 || ftruncate(fd, (long)tam))
        exit(20);
    arq = mmap(0, tam, 3, 1 /* SHARED */, fd, 0);
    if (arq == (void *)-1)
        exit(21);
    return fd;
}

static void mapear(int fd, u32 va, u32 tam, int prot, u32 off)
{
    if (mmap((void *)va, tam, prot, 0x12 /* PRIVATE|FIXED */, fd, (long)off) != (void *)va)
        exit(22);
}

/* Montagem de menu: liga pais, ordem e profundidade, como o módulo espera. */
static i32 montar(struct Node *x, struct Node **todos, i32 n, i32 prof)
{
    (void)todos; (void)n;
    typedef i32 (*Init)(struct Node *, struct Node **, i32, i32);
    i32 ordem = 0;
    x->depth = prof;
    for (i32 i = 0; i < x->count; i++) {
        struct Node *f = x->children[i];
        f->parent = x;
        f->serial = i + 1;
        f->order = f->state ? ++ordem : -1;
        if (!((Init)(CAUTION + INIT_VA + 1))(f, 0, 0, prof + 1))
            return 0;
    }
    return 1;
}

static i32 filhos(struct Node *x, struct Node ***f, i32 *n) { *f = x->children; *n = x->count; return 1; }
static i32 ler_ajuste(u32 id, void *saida) { (void)id; *(u8 *)saida = 0x5a; return 0; }

static void tabela(u32 vt)
{
    w(vt + 4*59, CAUTION + 0xb8e803);
    w(vt + 4*60, CAUTION + STOCK_CHILDREN);
    w(vt + 4*61, CAUTION + 0xb8e80b);
    w(vt + 4*62, CAUTION + INIT_VA + 1);
}

static void lista(u32 va, i32 n)
{
    for (i32 i = 0; i < n; i++)
        w(va + 4*(u32)i, CAUTION + SOBRA + 40*(u32)i);
}

static int igual(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }

static void caution(int estragar)
{
    int fd = abrir("/usr/lib/CautionConfig.so", C_FIM - SALTO);
    salto_de = C_DADOS;
    /* Início original; depois desfaz a pilha e vai para montar(). */
    B(INIT_VA, 0x2d,0xe9,0xf0,0x4f,0x87,0xb0,0x00,0xaf,0x99,0x46,0x00,0x23,
      0x4b,0x46, 0x07,0xb0, 0xbd,0xe8,0xf0,0x4f, 0xdf,0xf8,0x00,0xf0);
    w(INIT_VA + 24, (u32)&montar);
    B(STOCK_CHILDREN - 1, 0xdf,0xf8,0x00,0xf0);
    w(STOCK_CHILDREN + 3, (u32)&filhos);
    if (estragar)
        *em(INIT_VA + 11) = 0x24;

    tabela(BASE_VTABLE); tabela(AEL_VTABLE); tabela(ISO_VTABLE);
    tabela(MFNR_VTABLE); tabela(ISO_AUTO_VTABLE);
    w(ISO_VTABLE + 0x20, CAUTION + ISO_SUBITEM_WRAPPER);
    w(ISO_VTABLE + 0x24, CAUTION + ISO_SRNUM_WRAPPER);
    w(ISO_VTABLE + 0x28, CAUTION + ISO_SELECTED_WRAPPER);
    w(CAUTION_BKUP_READ_GOT, (u32)&ler_ajuste);

    for (u32 i = 0; i < 48; i++)
        no(SOBRA + 40*i, BASE_VTABLE, 0, 0, 1);
    /* Opções próprias dos itens desbloqueados: uma para cada, sem dono comum. */
    for (u32 i = 40; i < 46; i++)
        w(SOBRA + 0x1000 + 4*i, CAUTION + SOBRA + 40*i);
#define OPC(i) (CAUTION + SOBRA + 0x1000 + 4*(i))
    no(EXPOSURE_NODE, BASE_VTABLE, 0, 0, 1);
    no(METERING_NODE, BASE_VTABLE, 0, 0, 1);
    no(FACE_NODE, BASE_VTABLE, 0, 0, 1);
    no(ISO_NODE, ISO_VTABLE, CAUTION + ISO_RK_TABLE, ISO_RK_COUNT, 1);
    no(CUSTOM_STEP_NODE, BASE_VTABLE, OPC(40), 1, 1);
    no(MINSS_NODE, BASE_VTABLE, OPC(41), 1, CAUTION + MINSS_PROPERTIES);
    no(SPOT_NODE, BASE_VTABLE, OPC(42), 1, CAUTION + SPOT_PROPERTIES);
    no(AEL_NODE, AEL_VTABLE, OPC(43), 1, CAUTION + AEL_PROPERTIES);
    no(STD_NODE, BASE_VTABLE, OPC(44), 1, CAUTION + STD_PROPERTIES);
    no(AWB_LOCK_NODE, BASE_VTABLE, OPC(45), 1, CAUTION + AWB_LOCK_PROPERTIES);
    no(SOFTSKIN_NODE, BASE_VTABLE, 0, 0, 1);
    w(MINSS_PROPERTIES, CAUTION + 0xe0964c);
    w(MINSS_PROPERTIES + 4, 8);
    for (u32 i = 0; i < 8; i++)
        w(0xe0964c + 12*i, i + 1);

    lista(ISO_RK_TABLE, ISO_RK_COUNT);
    lista(ISO_TYPE24_TABLE, ISO_TYPE24_COUNT);
    w(ISO_TYPE24_TABLE, CAUTION + MFNR_NODE);
    w(ISO_TYPE24_TABLE + 4, CAUTION + ISO_AUTO_NODE);
    w(ISO_TYPE24_COUNT_VA, ISO_TYPE24_COUNT);
    lista(MFNR_DEFAULT_TABLE, MFNR_DEFAULT_COUNT);
    lista(MFNR_TYPE14_TABLE, MFNR_TYPE14_COUNT);
    w(MFNR_TYPE14_TABLE, CAUTION + MFNR_AUTO_OPTION);
    w(MFNR_TYPE14_TABLE + 4*(MFNR_TYPE14_COUNT-1), CAUTION + MFNR_HIGH_51200_OPTION);
    w(MFNR_TYPE14_COUNT_VA, MFNR_TYPE14_COUNT);
    no(MFNR_NODE, MFNR_VTABLE, CAUTION + MFNR_DEFAULT_TABLE, MFNR_DEFAULT_COUNT, 1);
    no(ISO_AUTO_NODE, ISO_AUTO_VTABLE, 0, 0, 1);
    no(MFNR_AUTO_OPTION, BASE_VTABLE, 0, 0, 1);
    no(MFNR_HIGH_51200_OPTION, BASE_VTABLE, 0, 0, 1);

    munmap(arq, C_FIM - SALTO);
    mapear(fd, CAUTION + C_DADOS, C_FIM - C_DADOS, 3, C_DADOS - SALTO);
    mapear(fd, CAUTION, C_DADOS - SALTO, 5, 0);
    close(fd);
}

static void views(int estragar)
{
    static const u32 paginas[TAB1_PAGE_COUNT] = {
        0xdb02a4, 0xdb02cc, 0xdb02f4, 0xdb1328, 0xdb0344, TAB1_PAGE_EXPOSURE,
        TAB1_PAGE_FLASH, 0xdb26b8, TAB1_PAGE_SOFTSKIN, 0xdb5698, 0xdb3768 };
    static const u32 linhas[5] = { EXPOSURE_NODE, ISO_NODE, METERING_NODE, FACE_NODE, CUSTOM_STEP_NODE };

    int fd = abrir("/usr/lib/viewUnified4.so", V4_FIM);
    salto_de = ~0u;
    B(VIEW4_MFNR_MODE_VA, 0x04,0x4b,0x05,0x4a,0x7b,0x44,0x80,0xb5,0x00,0xaf,0x9b,0x58,
      0x93,0xf8,0xa7,0x00,0x80,0xbd);
    munmap(arq, V4_FIM);
    mapear(fd, VIEW4, V4_FIM, 5, 0);
    close(fd);

    fd = abrir("/usr/lib/viewUnified2.so", V_FIM);
    B(VIEW2_AWB_LOCK_SUPPORT_VA, 0x04,0x4b,0x05,0x4a,0x7b,0x44,0x80,0xb5,0x00,0xaf,0x9b,0x58,
      0x93,0xf8,0xc4,0x01,0x80,0xbd);
    B(VIEW2_MFNR_LEVEL_READ_VA, 0x31,0xf5,0xd6,0xfd,0x02,0x28,0x01,0xd0,0x03,0x28,0x04,0xd1,
      0x10,0x48,0x07,0xf1);
    /* Conversores: após o início original, devolvem o próprio argumento. */
    B(VIEW2_PROC_TO_MODEL_VA, 0x2d,0xe9,0xf0,0x41,0x84,0xb0,0x00,0xaf,0x4f,0xf0,0xff,0x33,
      0x04,0x46,0x0e,0x46, 0x08,0x46,0x04,0xb0,0xbd,0xe8,0xf0,0x81);
    B(VIEW2_MODEL_TO_PROC_VA, 0xf0,0xb5,0x83,0xb0,0x16,0x4c,0x00,0xaf,0x06,0x46,0x0d,0x46,
      0xff,0xf7,0x26,0xfe, 0x30,0x46,0x03,0xb0,0xf0,0xbd);
    B(VIEW2_MODEL_TO_PROC_VA - 932, 0x70,0x47);
    B(MENU_CALL - 8, 0xbb,0x71,0x00,0xf1,0x18,0x00,0xbb,0x1d, 0x79,0xf6,0xe2,0xf8,
      0x20,0x46,0x97,0xf9,0x07,0x10);
    if (estragar)
        *em(MENU_CALL + 4) = 0x21;
    for (u32 i = 0; i < TAB1_PAGE_COUNT; i++) {
        no(paginas[i], BASE_VTABLE, 0, 0, 1);
        w(TAB1_PAGES + 4*i, VIEW + paginas[i]);
    }
    no(TAB1_PAGE_EXPOSURE, BASE_VTABLE, VIEW + LINHAS, 5, 1);
    for (u32 i = 0; i < 5; i++)
        w(LINHAS + 4*i, CAUTION + linhas[i]);
    no(TAB1_PAGE_SOFTSKIN, BASE_VTABLE, VIEW + TAB1_PAGE_SOFTSKIN_ROWS, 1, 1);
    w(TAB1_PAGE_SOFTSKIN_ROWS, CAUTION + SOFTSKIN_NODE);
    munmap(arq, V_FIM);
    mapear(fd, VIEW + V_DADOS, V_FIM - V_DADOS, 3, V_DADOS);
    mapear(fd, VIEW, V_DADOS, 5, 0);
    close(fd);
}

#define C(va) ((struct Node *)(CAUTION + (va)))
#define LE(a) (*(volatile u32 *)(a))

__attribute__((used, noreturn)) void principal(long *sp)
{
    char **argv = (char **)(sp + 1);
    const char *modo = sp[0] > 1 ? argv[1] : "normal";
    /* As de tela primeiro: o módulo começa quando vê a CautionConfig. */
    views(igual(modo, "menu"));
    caution(igual(modo, "init"));
    sleep(2); /* a thread do módulo confere a cada 50 ms */

    static struct Node aba;
    aba.vtable = (void *)(CAUTION + BASE_VTABLE);
    aba.children = (void *)(VIEW + TAB1_PAGES);
    aba.count = TAB1_PAGE_COUNT;
    aba.sort = -1;
    aba.state = 1;
    typedef i32 (*Init)(struct Node *, struct Node **, i32, i32);
    typedef i32 (*Filhos)(struct Node *, struct Node ***, i32 *);
    i32 ok = ((Init)aba.vtable[62])(&aba, 0, 0, 0);
    struct Node **pag = 0;
    i32 n = 0;
    ((Filhos)aba.vtable[60])(&aba, &pag, &n);

    struct Node *exp = pag[5];
    int certo = 1;
    if (n == 12) {
        static const u32 a[6] = { EXPOSURE_NODE, ISO_NODE, MINSS_NODE, METERING_NODE, FACE_NODE, SPOT_NODE };
        static const u32 b[3] = { CUSTOM_STEP_NODE, AEL_NODE, STD_NODE };
        for (i32 i = 0; i < 12; i++)
            certo &= pag[i]->serial == i + 1 && pag[i]->parent == &aba && pag[i]->depth == 1;
        for (i32 i = 0; i < 6; i++)
            certo &= exp->children[i] == C(a[i]) && exp->children[i]->parent == exp;
        for (i32 i = 0; i < 3; i++)
            certo &= pag[6]->children[i] == C(b[i]) && pag[6]->children[i]->parent == pag[6];
    } else {
        certo = pag == (void *)(VIEW + TAB1_PAGES) && exp->count == 5 &&
                C(CUSTOM_STEP_NODE)->parent == exp && !C(MINSS_NODE)->parent && !C(SPOT_NODE)->parent;
    }
    u8 v = 0;
    ((i32 (*)(u32, void *))LE(CAUTION + CAUTION_BKUP_READ_GOT))(MODEL_ID_PROP, &v);
    typedef u32 (*Conv)(u32, u32, u32);
    u32 p2m = ((Conv)(VIEW + VIEW2_PROC_TO_MODEL_VA + 1))(0, 0x51, 0);
    u32 m2p = ((Conv)(VIEW + VIEW2_MODEL_TO_PROC_VA + 1))(0x4d, 0, 0);
    printf("montou=%d paginas=%d exposicao=%d pele=%d arvore=%d awb=%d iso=%d nr=%d v4=%d conv=%x/%x menu=%d ajuste=%x\n",
           ok, n, exp->count, ((struct Node *)(VIEW + TAB1_PAGE_SOFTSKIN))->count, certo,
           LE(VIEW + VIEW2_AWB_LOCK_SUPPORT_VA) == 0x47702001u, C(ISO_NODE)->count, C(MFNR_NODE)->count,
           LE(VIEW4 + VIEW4_MFNR_MODE_VA) == 0x47702003u, p2m, m2p,
           LE(VIEW + MENU_CALL) != 0xf8e2f679u, v);
    fflush(0);
    exit(7);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__("mov r0, sp\n bic sp, sp, #7\n mov lr, #0\n b principal\n");
}
