/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Núcleo vazio do ZVE10 Unified. Não altera nenhum recurso da câmera: só prova
 * que carrega, conta as partidas e para de agir após falhas seguidas.
 *
 * Limite conhecido: esta proteção só existe depois que o carregador do sistema
 * aceita o binário. Antes disso (caso #59) quem protege é zvu_check/elf.py e o
 * teste com glibc 2.11 em ci/carregar.sh.
 */
#include "decisao.h"

#define PASTA "/setting/zvu"
#define ARQ_CONTADOR PASTA "/tentativas"
#define ARQ_NOVO PASTA "/tentativas.novo"
#define ARQ_DESLIGADO PASTA "/DESLIGADO"
#define ARQ_REGISTRO "/tmp/zvu.log"

#define SEGUNDOS_SAUDAVEL 60

/* Números de chamada do Linux ARM EABI. */
enum { S_READ = 3, S_WRITE, S_OPEN, S_CLOSE, S_ACCESS = 33, S_RENAME = 38,
       S_READLINK = 85, S_FSYNC = 118, S_NANOSLEEP = 162, S_SIGPROCMASK = 175 };
enum { ENOENT = 2, EINTR = 4 };
enum { O_WRONLY = 1, O_CREAT = 0100, O_TRUNC = 01000, O_APPEND = 02000,
       O_NOFOLLOW = 0100000, O_CLOEXEC = 02000000 };

long zvu_sys(long n, long a, long b, long c, long d);
long zvu_criar_vigia(void *topo_da_pilha);
void zvu_vigia(void);

static unsigned char pilha[8192] __attribute__((aligned(16)));

#define P(x) ((long)(x))

static long ler(const char *caminho, char *buf, long max)
{
    long fd = zvu_sys(S_OPEN, P(caminho), O_CLOEXEC, 0, 0);
    if (fd < 0)
        return fd;
    long n = zvu_sys(S_READ, fd, P(buf), max, 0);
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
    return n;
}

static void registrar(const char *texto)
{
    long n = 0;
    while (texto[n])
        n++;
    long fd = zvu_sys(S_OPEN, P(ARQ_REGISTRO),
                      O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW | O_CLOEXEC, 0644, 0);
    if (fd < 0)
        return;
    zvu_sys(S_WRITE, fd, P(texto), n, 0);
    zvu_sys(S_CLOSE, fd, 0, 0, 0);
}

/* Grava ao lado e troca de nome: queda de energia não deixa contador pela metade. */
static int gravar_contador(int valor)
{
    char texto[2] = { (char)('0' + valor), '\n' };
    long fd = zvu_sys(S_OPEN, P(ARQ_NOVO),
                      O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644, 0);
    if (fd < 0)
        return 0;
    int ok = zvu_sys(S_WRITE, fd, P(texto), 2, 0) == 2;
    ok = zvu_sys(S_FSYNC, fd, 0, 0, 0) == 0 && ok;
    ok = zvu_sys(S_CLOSE, fd, 0, 0, 0) == 0 && ok;
    return ok && zvu_sys(S_RENAME, P(ARQ_NOVO), P(ARQ_CONTADOR), 0, 0) == 0;
}

/* Roda em thread própria, com todos os sinais bloqueados. */
__attribute__((used)) void zvu_vigia(void)
{
    long espera[2] = { SEGUNDOS_SAUDAVEL, 0 };
    while (zvu_sys(S_NANOSLEEP, P(espera), P(espera), 0, 0) == -EINTR)
        ;
    registrar(gravar_contador(0) ? "zvu: partida saudavel\n" : "zvu: falha ao zerar contador\n");
}

__attribute__((visibility("default"))) void zvu_inicio(void)
{
    char buf[256];
    long n = zvu_sys(S_READLINK, P("/proc/self/exe"), P(buf), sizeof(buf), 0);
    if (!(n > 0 && n < (long)sizeof(buf) && zvu_e_processo_principal(buf, n)))
        return;

    n = ler("/version.txt", buf, 64);
    int firmware_ok = n > 0 && zvu_e_firmware_suportado(buf, n);
    /* Qualquer resposta diferente de "não existe" conta como desligado. */
    int desligado = zvu_sys(S_ACCESS, P(ARQ_DESLIGADO), 0, 0, 0) != -ENOENT;
    n = ler(ARQ_CONTADOR, buf, 8);
    int contador = n == -ENOENT ? ZVU_CONTADOR_AUSENTE
                 : n < 0 ? ZVU_CONTADOR_INVALIDO : zvu_ler_contador(buf, n);

    switch (zvu_decidir(1, firmware_ok, desligado, contador)) {
    case ZVU_ATIVAR:
        break;
    case ZVU_OUTRO_FIRMWARE:
        registrar("zvu: firmware nao suportado, inativo\n");
        return;
    case ZVU_DESLIGADO:
        registrar("zvu: desligado pelo usuario\n");
        return;
    case ZVU_CONTADOR_RUIM:
        registrar("zvu: contador invalido, inativo\n");
        return;
    case ZVU_MODO_SEGURO:
        registrar("zvu: modo seguro apos falhas seguidas\n");
        return;
    default:
        return;
    }

    if (!gravar_contador(contador < 0 ? 1 : contador + 1)) {
        registrar("zvu: sem contador gravavel, inativo\n");
        return;
    }

    unsigned long todos[2] = { ~0ul, ~0ul }, antes[2];
    if (zvu_sys(S_SIGPROCMASK, 2 /* SIG_SETMASK */, P(todos), P(antes), 8) != 0)
        return;
    long tid = zvu_criar_vigia(pilha + sizeof(pilha));
    zvu_sys(S_SIGPROCMASK, 2, P(antes), 0, 8);
    registrar(tid > 0 ? "zvu: nucleo ativo\n" : "zvu: vigia nao iniciou\n");
}
