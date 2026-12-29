/* Teste no PC: cc -Wall -Wextra -Werror decisao.c teste_decisao.c && ./a.out */
#include "decisao.h"
#include <stdio.h>
#include <string.h>

static int falhas, total;
#define OK(c) (total++, (c) ? 0 : (falhas++, printf("FALHOU linha %d: %s\n", __LINE__, #c)))
#define EXE(s) zvu_e_processo_principal(s, (long)strlen(s))
#define FW(s) zvu_e_firmware_suportado(s, (long)strlen(s))
#define CONT(s) zvu_ler_contador(s, (long)strlen(s))

int main(void)
{
    OK(EXE("/usr/bin/im.elf"));
    OK(EXE("/im.elf"));
    OK(!EXE("im.elf"));
    OK(!EXE("/usr/bin/xim.elf"));
    OK(!EXE("/usr/bin/im.elf (deleted)"));
    OK(!EXE("/im.elf/sh"));
    OK(!EXE(""));

    OK(FW("30110_06.2026060501"));
    OK(FW("30110_06.2026060501\n"));
    OK(FW("30110_06.2026060501\r\n"));
    OK(!FW("30110_05.2025031501"));
    OK(!FW("30110_06.20260605011"));
    OK(!FW("30110_06.202606050"));
    OK(!FW("\n"));
    OK(!FW(""));

    OK(CONT("0") == 0);
    OK(CONT("3\n") == 3);
    OK(CONT("9") == 9);
    OK(CONT("") == ZVU_CONTADOR_INVALIDO);
    OK(CONT("\n") == ZVU_CONTADOR_INVALIDO);
    OK(CONT("12") == ZVU_CONTADOR_INVALIDO);
    OK(CONT("-1") == ZVU_CONTADOR_INVALIDO);
    OK(CONT("a") == ZVU_CONTADOR_INVALIDO);

    /* Todas as combinações: só ativa com tudo certo. */
    for (int p = 0; p < 2; p++)
        for (int f = 0; f < 2; f++)
            for (int d = 0; d < 2; d++)
                for (int c = ZVU_CONTADOR_INVALIDO; c <= 9; c++) {
                    int devia = p && f && !d && c != ZVU_CONTADOR_INVALIDO && c < ZVU_MAX_TENTATIVAS;
                    OK((zvu_decidir(p, f, d, c) == ZVU_ATIVAR) == devia);
                }
    OK(zvu_decidir(1, 1, 0, 3) == ZVU_MODO_SEGURO);
    OK(zvu_decidir(1, 1, 0, ZVU_CONTADOR_INVALIDO) == ZVU_CONTADOR_RUIM);
    printf("%d verificacoes, %d falhas\n", total, falhas);
    return falhas != 0;
}
