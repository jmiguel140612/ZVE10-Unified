/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Núcleo vazio do ZVE10 Unified. Não altera nenhum recurso da câmera: só prova
 * que carrega, conta as partidas e para de agir após falhas seguidas.
 *
 * Gravação: /setting é uma partição FAT na memória interna, e /tmp também fica
 * na memória interna, junto de /etc. Por isso o núcleo nunca cria, aumenta,
 * apaga nem renomeia arquivos: só troca bytes de um arquivo de 3 bytes que o
 * instalador já deixou pronto. Se ele faltar, o núcleo não age.
 *
 * Limite conhecido: esta proteção só existe depois que o carregador do sistema
 * aceita o binário. Antes disso (caso #59) quem protege é zvu_check/elf.py e o
 * teste com glibc 2.11 em ci/carregar.sh.
 */
#include "decisao.h"

#define ARQ_ESTADO "/setting/zvu/estado"
#define ARQ_DESLIGADO "/setting/zvu/DESLIGADO"

/* Curto para que desligar logo após ligar raramente pareça travamento. O tempo
 * em suspensão não conta. Módulos terão a própria janela de teste. */
#define SEGUNDOS_SAUDAVEL 20

/* Números de chamada do Linux ARM EABI. */
enum { S_READ = 3, S_WRITE, S_OPEN, S_CLOSE, S_ACCESS = 33,
       S_READLINK = 85, S_FSYNC = 118, S_NANOSLEEP = 162, S_SIGPROCMASK = 175 };
enum { ENOENT = 2, EINTR = 4 };
enum { O_WRONLY = 1, O_NOFOLLOW = 0100000, O_CLOEXEC = 02000000 };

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

static int gravar_estado(int contador, char letra)
{
    char texto[ZVU_TAM_ESTADO] = { (char)('0' + contador), letra, '\n' };
    long fd = zvu_sys(S_OPEN, P(ARQ_ESTADO), O_WRONLY | O_NOFOLLOW | O_CLOEXEC, 0, 0);
    if (fd < 0)
        return 0;
    int ok = zvu_sys(S_WRITE, fd, P(texto), ZVU_TAM_ESTADO, 0) == ZVU_TAM_ESTADO;
    ok = zvu_sys(S_FSYNC, fd, 0, 0, 0) == 0 && ok;
    return zvu_sys(S_CLOSE, fd, 0, 0, 0) == 0 && ok;
}

/* Roda em thread própria, com todos os sinais bloqueados. */
__attribute__((used)) void zvu_vigia(void)
{
    long espera[2] = { SEGUNDOS_SAUDAVEL, 0 };
    while (zvu_sys(S_NANOSLEEP, P(espera), P(espera), 0, 0) == -EINTR)
        ;
    gravar_estado(0, 'S');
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
    n = ler(ARQ_ESTADO, buf, 8);
    int contador = n < 0 ? ZVU_ESTADO_INVALIDO : zvu_ler_estado(buf, n);

    if (zvu_decidir(1, firmware_ok, desligado, contador) != ZVU_ATIVAR)
        return;
    if (!gravar_estado(contador + 1, 'A'))
        return;

    unsigned long todos[2] = { ~0ul, ~0ul }, antes[2];
    if (zvu_sys(S_SIGPROCMASK, 2 /* SIG_SETMASK */, P(todos), P(antes), 8) != 0)
        return;
    zvu_criar_vigia(pilha + sizeof(pilha));
    zvu_sys(S_SIGPROCMASK, 2, P(antes), 0, 8);
}
