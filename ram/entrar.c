/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Põe o núcleo no programa da câmera já ligado, só na RAM. Não muda nada na
 * partida: tirar a energia desfaz tudo.
 *
 * Uso: entrar conferir | entrar ligar
 *   conferir  só lê: firmware, processo e biblioteca. Não para a câmera.
 *   ligar     congela o programa da câmera, copia, instala e solta.
 *
 * Congelar todas as threads antes de alterar código, conferir onde cada uma parou
 * e tentar de novo: ideia de qn06142/zv-e10-re (mods/mlv2/mlv2_guard.c), que
 * relata o método funcionando numa ZV-E10. O código daqui é próprio.
 */
#include <stdint.h>
#include "../nucleo/decisao.h"
#include "../nucleo/ram.h"

typedef uint32_t u32;
long zvu_sys(long n, long a, long b, long c, long d);
long zvu_sys6(long n, long a, long b, long c, long d, long e, long f);

enum { S_READ = 3, S_WRITE, S_OPEN, S_CLOSE, S_PTRACE = 26, S_KILL = 37, S_WAIT4 = 114, S_MPROTECT = 125,
       S_NANOSLEEP = 162, S_SIGPROCMASK = 175, S_PREAD = 180, S_MMAP2 = 192, S_GETDENTS64 = 217, S_TKILL = 238,
       S_CACHEFLUSH = 0xf0002 };
enum { ESCREVER = 5, CONTINUAR = 7, LER_REGS = 12, POR_REGS, PRENDER = 16, SOLTAR, ATE_CHAMADA = 24 };
enum { SIGILL = 4, SIGTRAP, SIGBUS = 7, SIGFPE, SIGSEGV = 11, SIGCONT = 18, SIGSTOP = 19, WNOHANG = 1, WALL = 0x40000000, ESRCH = 3 };
enum { SP = 13, LR, PC, CPSR, ORIG_R0, N_REGS };
enum { MAX_THREADS = 1024, MAX_LIB = 0x10000, PILHA = 0x8000, MAX_FAIXAS = 32 };
#define PARADA 0xe7f001f0u /* a instrução que o núcleo executa ao terminar */
#define PASTA "/tmp_bt/zvu/"
#define P(x) ((long)(x))
#define ERRO(r) ((unsigned long)(r) >= 0xfffff000ul)

typedef struct { u32 inicio, fim; } Faixa;
static u32 lib[MAX_LIB / 4 + 1], volta[MAX_LIB / 4 + 1];
static u32 tam_lib, tam_total, entrada, n_seg;
static const u32 *segs;
static int tids[MAX_THREADS], sinal[MAX_THREADS], n_tids, pid, memoria = -1;
static Faixa proibidas[MAX_FAIXAS], libc;
static int n_proibidas;

static long tam(const char *s) { long n = 0; while (s[n]) n++; return n; }
static void dizer(const char *s) { zvu_sys(S_WRITE, 1, P(s), tam(s), 0); }
static void linha(const char *s) { dizer(s); dizer("\n"); }
static void dormir(long ms)
{
    long t[2] = { 0, ms * 1000000 };
    zvu_sys(S_NANOSLEEP, P(t), 0, 0, 0);
}
static int igual(const char *a, const char *b, long n)
{
    for (long i = 0; i < n; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}
static int contem(const char *s, const char *parte)
{
    for (long k = tam(parte); *s; s++) {
        long i = 0;
        while (i < k && s[i] && s[i] == parte[i])
            i++;
        if (i == k)
            return 1;
    }
    return 0;
}

static long ler_arquivo(const char *nome, void *onde, long max)
{
    long fd = zvu_sys(S_OPEN, P(nome), 0, 0, 0), n = 0, k;
    if (fd < 0)
        return fd;
    while (n < max && (k = zvu_sys(S_READ, fd, P(onde) + n, max - n, 0)) > 0)
        n += k;
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
    return n;
}

/* "/proc/" + n + fim */
static const char *caminho(int n, const char *fim)
{
    static char t[64];
    static const u32 casas[7] = { 1000000, 100000, 10000, 1000, 100, 10, 1 };
    char *p = t;
    for (const char *s = "/proc/"; *s; s++)
        *p++ = *s;
    int comecou = 0;
    for (int i = 0; i < 7; i++) {
        char d = '0';
        while ((u32)n >= casas[i])
            n -= (int)casas[i], d++;
        if (d != '0' || comecou || i == 6)
            *p++ = d, comecou = 1;
    }
    while (*fim)
        *p++ = *fim++;
    *p = 0;
    return t;
}

/* Chama f para cada nome numérico da pasta; para se f devolver menos que zero. */
static int numeros(const char *pasta, int (*f)(int))
{
    static uint64_t buf[256];
    long fd = zvu_sys(S_OPEN, P(pasta), 0, 0, 0), n;
    int r = 0;
    if (fd < 0)
        return -1;
    while (r >= 0 && (n = zvu_sys(S_GETDENTS64, fd, P(buf), sizeof(buf), 0)) > 0)
        for (long i = 0; r >= 0 && i < n;) {
            const uint8_t *e = (const uint8_t *)buf + i;
            const char *s = (const char *)e + 19;
            int v = 0;
            while (*s >= '0' && *s <= '9' && v < 1000000)
                v = v * 10 + (*s++ - '0');
            if (v && !*s)
                r = f(v);
            i += e[16] | e[17] << 8;
        }
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
    return r;
}

static int achar_camera(int n)
{
    char nome[8];
    if (ler_arquivo(caminho(n, "/comm"), nome, 8) == 7 && igual(nome, "im.elf\n", 7)) {
        if (pid)
            return -1; /* dois iguais: não dá para saber qual é */
        pid = n;
    }
    return 0;
}

static int conferir_lib(void)
{
    long n = ler_arquivo(PASTA "libzvu_ram.so", lib, MAX_LIB + 1);
    const uint8_t *b = (const uint8_t *)lib;
    if (n < 512 || n > MAX_LIB || lib[0] != 0x464c457fu || lib[1] != 0x00010101u || lib[4] != 0x00280003u)
        return 0;
    tam_lib = (u32)n;
    entrada = lib[6];
    n_seg = b[44] | (u32)b[45] << 8;
    if (lib[7] != 52 || n_seg > 8 || entrada & 3)
        return 0;
    segs = lib + 13;
    int na_entrada = 0;
    for (u32 i = 0; i < n_seg; i++) {
        const u32 *s = segs + 8 * i;
        if (s[0] != 1)
            continue;
        if (s[1] & 3 || s[2] & 3 || s[4] > s[5] || s[1] > tam_lib || s[4] > tam_lib - s[1] || s[2] > 0x100000 ||
            s[5] > 0x100000 || (s[6] & 3) == 3 || s[2] < tam_total)
            return 0;
        na_entrada |= s[6] & 1 && entrada >= s[2] && entrada < s[2] + s[4];
        tam_total = (s[2] + s[5] + 0xfff) & ~0xfffu;
    }
    return na_entrada;
}

/* ---- congelar e soltar ---- */
static long traco(long pedido, int t, long a, void *b) { return zvu_sys(S_PTRACE, pedido, t, a, P(b)); }

/* Sinal que parou a thread; 0 se ela acabou, -1 se não respondeu a tempo. */
static int esperar(int t, int ms)
{
    for (; ms > 0; ms--) {
        int st = 0;
        long r = zvu_sys(S_WAIT4, t, P(&st), WALL | WNOHANG, 0);
        if (r == t)
            return (st & 0xff) == 0x7f ? st >> 8 & 0xff : 0;
        if (r < 0)
            return 0;
        dormir(1);
    }
    return -1;
}

static int falha_ao_prender;
static int prender(int t)
{
    for (int i = 0; i < n_tids; i++)
        if (tids[i] == t)
            return 0;
    if (n_tids == MAX_THREADS)
        return -1;
    long r = traco(PRENDER, t, 0, 0);
    if (r == -ESRCH)
        return 0; /* acabou de encerrar */
    if (r < 0)
        return -1;
    int s;
    /* Outro sinal pode chegar antes: entrega e continua esperando a parada. */
    while ((s = esperar(t, 2000)) > 0 && s != SIGSTOP)
        traco(CONTINUAR, t, 0, (void *)(long)s);
    if (s == 0)
        return 0;
    if (s < 0) {
        falha_ao_prender = 1;
        return -1;
    }
    sinal[n_tids] = 0;
    tids[n_tids++] = t;
    return 1;
}

static void soltar(void)
{
    while (n_tids) {
        n_tids--;
        traco(SOLTAR, tids[n_tids], 0, (void *)(long)sinal[n_tids]);
    }
    /* Uma parada que ficou pendente congelaria a câmera inteira: este sinal a cancela. */
    if (falha_ao_prender)
        zvu_sys(S_KILL, pid, SIGCONT, 0, 0);
}

static int prender_todas(void)
{
    for (int volta_n = 0; volta_n < 10; volta_n++) {
        int antes = n_tids;
        if (numeros(caminho(pid, "/task"), prender) < 0)
            return 0;
        if (n_tids && n_tids == antes)
            return 1; /* nenhuma nova: o programa está inteiro parado */
    }
    return 0;
}

static u32 hex(const char **s)
{
    u32 v = 0;
    for (;; (*s)++) {
        u32 c = (u32)**s, d = c - '0' < 10 ? c - '0' : c - 'a' < 6 ? c - 'a' + 10 : 16;
        if (d > 15)
            return v;
        v = v << 4 | d;
    }
}

/* Código que o núcleo altera (nenhuma thread pode estar parada nele) e o da libc. */
static void linha_do_mapa(const char *s)
{
    Faixa f;
    f.inicio = hex(&s);
    s++;
    f.fim = hex(&s);
    if (s[1] != 'r' || s[3] != 'x')
        return;
    if ((contem(s, "/libObj.so") || contem(s, "/viewUnified") || contem(s, "/libmpr.so")) && n_proibidas < MAX_FAIXAS)
        proibidas[n_proibidas++] = f;
    if (!libc.fim && (contem(s, "/libc-") || contem(s, "/libc.so")))
        libc = f;
}
static int ler_mapa(void)
{
    static char buf[1024], l[256];
    long fd = zvu_sys(S_OPEN, P(caminho(pid, "/maps")), 0, 0, 0), n, k = 0;
    n_proibidas = 0;
    libc.fim = 0;
    if (fd < 0)
        return 0;
    while ((n = zvu_sys(S_READ, fd, P(buf), sizeof(buf), 0)) > 0)
        for (long i = 0; i < n; i++) {
            if (buf[i] != '\n') {
                if (k < (long)sizeof(l) - 1)
                    l[k++] = buf[i];
                continue;
            }
            l[k] = 0;
            k = 0;
            linha_do_mapa(l);
        }
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
    return libc.fim && n_proibidas && n_proibidas < MAX_FAIXAS;
}

static int copiar_daqui(u32 onde, void *para, u32 n)
{
    return zvu_sys6(S_PREAD, memoria, P(para), (long)n, 0, (long)onde, 0) == (long)n;
}

/* Todas paradas fora do código que vai mudar? */
static int lugar_seguro(void)
{
    u32 r[N_REGS];
    for (int i = 0; i < n_tids; i++) {
        if (traco(LER_REGS, tids[i], 0, r) < 0)
            return 0;
        for (int k = 0; k < n_proibidas; k++)
            if (r[PC] >= proibidas[k].inicio && r[PC] < proibidas[k].fim)
                return 0;
    }
    return 1;
}

/* ---- usar uma thread parada ---- */
static int escolhida;
static u32 guardados[N_REGS], chamada;

/* Mostra onde parou: "passo NOME: valor". */
static void anotar(const char *nome, u32 v)
{
    char t[12];
    for (int i = 0; i < 8; i++) {
        u32 d = v >> (28 - 4 * i) & 15;
        t[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
    }
    t[8] = 0;
    dizer("passo ");
    dizer(nome);
    dizer(": ");
    linha(t);
}

static void preparar(u32 r[N_REGS], u32 pc)
{
    for (int i = 0; i < N_REGS; i++)
        ((volatile u32 *)r)[i] = guardados[i];
    r[PC] = pc;
    r[CPSR] &= ~0x0600fc20u; /* modo ARM, fora de bloco condicional */
    r[ORIG_R0] = ~0u;
}

/* Espera a parada nossa; um sinal da câmera fica guardado para a saída. */
static int ate_parada(long modo, int ms)
{
    for (;;) {
        if (traco(modo, tids[escolhida], 0, 0) < 0)
            return 0;
        int s = esperar(tids[escolhida], ms);
        if (s == SIGTRAP)
            return 1;
        /* Erro do nosso código: não continua nem repassa à câmera. */
        if (s <= 0 || s == SIGILL || s == SIGBUS || s == SIGFPE || s == SIGSEGV)
            return 0;
        sinal[escolhida] = s;
    }
}

/* Faz a câmera pedir algo ao kernel, como se ela mesma tivesse pedido. */
static u32 pedir(u32 n, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    u32 r[N_REGS];
    preparar(r, chamada);
    r[0] = a, r[1] = b, r[2] = c, r[3] = d, r[4] = e, r[5] = f, r[7] = n;
    if (traco(POR_REGS, tids[escolhida], 0, r) < 0 || !ate_parada(ATE_CHAMADA, 3000) ||
        !ate_parada(ATE_CHAMADA, 3000) || traco(LER_REGS, tids[escolhida], 0, r) < 0)
        return ~0u;
    return r[0];
}

static int achar_chamada(void)
{
    for (u32 a = libc.inicio; a < libc.fim; a += sizeof(volta) & ~0xfffu) {
        u32 n = libc.fim - a;
        if (n > (sizeof(volta) & ~0xfffu))
            n = sizeof(volta) & ~0xfffu;
        if (!copiar_daqui(a, volta, n))
            return 0;
        for (u32 i = 0; i < n / 4; i++)
            if (volta[i] == 0xef000000u) { /* svc 0 */
                chamada = a + 4 * i;
                return 1;
            }
    }
    return 0;
}

static int escolher(void)
{
    /* Quem mostra EINTR (-4) dormia com prazo e, no kernel da câmera, perderia o resto dele. */
    for (int i = 0; i < n_tids; i++)
        if (traco(LER_REGS, tids[i], 0, guardados) >= 0 && guardados[0] != (u32)-4) {
            escolhida = i;
            return 1;
        }
    return 0;
}

static int copiar_para(u32 base)
{
    for (u32 i = 0; i < n_seg; i++) {
        const u32 *s = segs + 8 * i;
        if (s[0] != 1)
            continue;
        for (u32 k = 0; k < s[4]; k += 4)
            if (traco(ESCREVER, tids[escolhida], (long)(base + s[2] + k), (void *)(uintptr_t)lib[(s[1] + k) / 4]) < 0) {
                anotar("copia", s[2] + k);
                return 0;
            }
        u32 n = (s[4] + 3) & ~3u;
        if (!copiar_daqui(base + s[2], volta, n)) {
            anotar("leitura", s[2]);
            return 0;
        }
        for (u32 k = 0; k < n / 4; k++)
            if (volta[k] != lib[s[1] / 4 + k]) {
                anotar("comparacao", s[2] + 4 * k);
                return 0;
            }
        u32 pagina = s[2] & ~0xfffu; /* o segmento pode começar no meio dela */
        if (pedir(S_MPROTECT, base + pagina, (s[2] + s[5] - pagina + 0xfff) & ~0xfffu, s[6] & 1 ? 5 : s[6] & 2 ? 3 : 1, 0, 0, 0) != 0) {
            anotar("permissao", s[2]);
            return 0;
        }
    }
    u32 e = pedir(S_CACHEFLUSH, base, base + tam_total, 0, 0, 0, 0);
    if (e)
        anotar("cache", e);
    return !e;
}

/* Com tudo parado: reserva memória, copia e executa a instalação. Devolve a resposta do núcleo. */
static u32 instalar(void)
{
    u32 r[N_REGS], resposta = 0;
    if (!escolher() || !achar_chamada()) {
        anotar("chamada", chamada);
        return 0;
    }
    /* Página proibida entre o núcleo e a pilha: um estouro para ali. */
    u32 base = pedir(S_MMAP2, 0, tam_total + 0x1000 + PILHA, 3, 0x22 /* privada, sem arquivo */, ~0u, 0);
    if (ERRO(base)) {
        anotar("memoria", base);
    } else if (pedir(S_MPROTECT, base + tam_total, 0x1000, 0, 0, 0, 0) != 0) {
        anotar("protecao", base);
    } else if (copiar_para(base)) {
        preparar(r, base + entrada);
        r[SP] = base + tam_total + 0x1000 + PILHA;
        r[LR] = 0;
        u32 fim = 0;
        int parou = traco(POR_REGS, tids[escolhida], 0, r) >= 0 && ate_parada(CONTINUAR, 5000);
        if (parou && traco(LER_REGS, tids[escolhida], 0, r) >= 0 && copiar_daqui(r[PC], &fim, 4) && fim == PARADA) {
            resposta = r[0];
        } else {
            /* Se ainda corre, para onde estiver, para poder devolver os registradores. */
            if (traco(LER_REGS, tids[escolhida], 0, r) < 0) {
                zvu_sys(S_TKILL, tids[escolhida], SIGSTOP, 0, 0);
                esperar(tids[escolhida], 2000);
                traco(LER_REGS, tids[escolhida], 0, r);
            }
            anotar("nucleo, posicao", r[PC] - base);
        }
    }
    if (traco(POR_REGS, tids[escolhida], 0, guardados) < 0)
        linha("AVISO: nao consegui devolver a thread; desligue e tire a bateria");
    return resposta;
}

static int ligar(void)
{
    /* Cabo solto ou Ctrl-C não podem encerrar isto com a câmera congelada. */
    static const u32 todos[2] = { ~0u, ~0u };
    zvu_sys(S_SIGPROCMASK, 2 /* SETMASK */, P(todos), 0, 8);
    for (int i = 0; i < 40; i++) {
        falha_ao_prender = 0;
        if (prender_todas()) {
            if (memoria < 0)
                memoria = (int)zvu_sys(S_OPEN, P(caminho(pid, "/mem")), 0, 0, 0);
            if (memoria < 0 || !ler_mapa()) {
                soltar();
                linha("RECUSADO: nao achei as bibliotecas da camera; nada foi alterado");
                return 1;
            }
            if (lugar_seguro()) {
                u32 r = instalar();
                soltar();
                static const char textos[5][72] = {
                    "FALHOU: a instalacao nao terminou; desligue e tire a bateria",
                    "PRONTO: nucleo na RAM; tirar a energia desfaz",
                    "RECUSADO: firmware diferente", "RECUSADO: lista de modulos invalida ou vazia",
                    "RECUSADO: bytes diferentes dos esperados, ou ja estava ligado" };
                linha(textos[r < 5 ? r : 0]);
                return r != ZVU_RAM_PRONTO;
            }
        }
        soltar();
        dormir(50);
    }
    linha("RECUSADO: a camera nao ficou parada num ponto seguro; nada foi alterado");
    return 1;
}

__attribute__((used)) int principal(long *sp)
{
    char **argv = (char **)(sp + 1);
    char texto[64];
    int quer_ligar = sp[0] == 2 && tam(argv[1]) == 5 && igual(argv[1], "ligar", 5);
    if (!quer_ligar && !(sp[0] == 2 && tam(argv[1]) == 8 && igual(argv[1], "conferir", 8))) {
        linha("uso: entrar conferir | entrar ligar");
        return 2;
    }
    if (!zvu_e_firmware_suportado(texto, ler_arquivo("/version.txt", texto, sizeof(texto)))) {
        linha("RECUSADO: firmware diferente do 2.03");
        return 1;
    }
    if (!conferir_lib()) {
        linha("RECUSADO: biblioteca ausente ou invalida");
        return 1;
    }
    if (numeros("/proc", achar_camera) < 0 || !pid) {
        linha("RECUSADO: programa da camera nao encontrado");
        return 1;
    }
    if (!quer_ligar) {
        linha("CONFERIDO: firmware, biblioteca e programa; nada foi alterado");
        return 0;
    }
    return ligar();
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__("mov r0, sp\n bic sp, sp, #7\n mov lr, #0\n bl principal\n mov r7, #248\n svc #0\n udf #0\n");
}
