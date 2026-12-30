/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Núcleo do ZVE10 Unified. Conta as partidas, para de agir após falhas seguidas
 * e só então liga os módulos pedidos em /setting/zvu/modulos. Sem esse arquivo,
 * não altera nenhum recurso da câmera.
 *
 * Gravação: /setting é uma partição FAT na memória interna, e /tmp também fica
 * na memória interna, junto de /etc. Por isso o núcleo nunca cria, aumenta,
 * apaga nem renomeia arquivos: só troca bytes de um arquivo de 3 bytes que o
 * instalador já deixou pronto. Se ele faltar, o núcleo não age. As escolhas da
 * aba seguem a mesma regra, num arquivo de 6 bytes (mod_ajustes.c).
 *
 * Limite conhecido: esta proteção só existe depois que o carregador do sistema
 * aceita o binário. Antes disso (caso #59) quem protege é zvu_check/elf.py e o
 * teste com glibc 2.11 em ci/carregar.sh.
 */
#include "nucleo.h"
#include "dupla.h"
#include "ram.h"

#define ARQ_ESTADO ZVU_PASTA "estado"
#define ARQ_MODULOS ZVU_PASTA "modulos"
#define ARQ_DESLIGADO ZVU_PASTA "DESLIGADO"

/* Curto para que desligar logo após ligar raramente pareça travamento. O tempo
 * em suspensão não conta. Não cobre um módulo que falhe mais tarde, ao abrir um
 * menu: aí a câmera liga normalmente e o módulo pode ser desligado por USB. */
#define SEGUNDOS_SAUDAVEL 20

/* Números de chamada do Linux ARM EABI. */
enum { S_READ = 3, S_WRITE, S_OPEN, S_CLOSE, S_ACCESS = 33,
       S_READLINK = 85, S_FSYNC = 118, S_NANOSLEEP = 162, S_SIGPROCMASK = 175 };
enum { ENOENT = 2, EINTR = 4 };
enum { O_WRONLY = 1, O_NOFOLLOW = 0100000, O_CLOEXEC = 02000000 };

#ifndef ZVU_RAM
static unsigned char pilha[8192] __attribute__((aligned(16)));
#endif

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

static void liberar_video(unsigned modulos)
{
    zvu_video_liberado = (modulos & ZVU_MOD_VIDEO ? 1u << ZVU_VIDEO_HD : 0) |
                         (modulos & ZVU_MOD_VIDEO_4K ? 1u << ZVU_VIDEO_4K : 0);
}

#ifdef ZVU_RAM
/* Chamada por ram/entrar.c dentro da câmera, com todas as threads dela paradas:
 * não pode chamar função da câmera nem esperar por nada. Não grava arquivos.
 * Os menus de exposição não entram aqui: a câmera só monta o menu ao ligar. */
__attribute__((used)) int zvu_ram_entrar(void)
{
    char buf[ZVU_TAM_MODULOS];
    long n = ler("/version.txt", buf, sizeof(buf));
    if (n <= 0 || !zvu_e_firmware_suportado(buf, n))
        return ZVU_RAM_FIRMWARE;
    unsigned modulos = zvu_ler_modulos(buf, ler(ARQ_MODULOS, buf, sizeof(buf)));
    if (!(modulos & ZVU_MOD_DUPLA) || modulos & (ZVU_MOD_EXPOSICAO | ZVU_MOD_TRAVA_AWB | ZVU_MOD_MFNR))
        return ZVU_RAM_MODULOS;
    liberar_video(modulos);
    return zvu_dupla_tentar() == 1 ? ZVU_RAM_PRONTO : ZVU_RAM_DIFERENTE;
}
#else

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
static void zvu_vigia(void)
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

    n = ler(ARQ_MODULOS, buf, ZVU_TAM_MODULOS);
    unsigned modulos = zvu_ler_modulos(buf, n);

    unsigned long todos[2] = { ~0ul, ~0ul }, antes[2];
    if (zvu_sys(S_SIGPROCMASK, 2 /* SIG_SETMASK */, P(todos), P(antes), 8) != 0)
        return;
    /* Sem o vigia a partida nunca seria confirmada; então nenhum módulo liga. */
    if (zvu_criar_thread(pilha + sizeof(pilha), zvu_vigia) > 0 && modulos) {
        zvu_exposicao_iniciar(modulos);
        liberar_video(modulos);
        if (modulos & ZVU_MOD_DUPLA)
            zvu_dupla_iniciar();
    }
    zvu_sys(S_SIGPROCMASK, 2, P(antes), 0, 8);
}
#endif
