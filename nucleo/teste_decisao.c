/* Teste no PC: cc -Wall -Wextra -Werror decisao.c teste_decisao.c && ./a.out */
#include "decisao.h"
#include <stdio.h>
#include <string.h>

static int falhas, total;
#define OK(c) (total++, (c) ? 0 : (falhas++, printf("FALHOU linha %d: %s\n", __LINE__, #c)))
#define EXE(s) zvu_e_processo_principal(s, (long)strlen(s))
#define FW(s) zvu_e_firmware_suportado(s, (long)strlen(s))
#define MOD(s) zvu_ler_modulos(s, (long)sizeof(s) - 1)
#define EST(s) zvu_ler_estado(s, (long)strlen(s))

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

    OK(EST("0-\n") == 0);
    OK(EST("3A\n") == 3);
    OK(EST("9S\n") == 9);
    OK(EST("") == ZVU_ESTADO_INVALIDO);
    OK(EST("0") == ZVU_ESTADO_INVALIDO);
    OK(EST("0-") == ZVU_ESTADO_INVALIDO);
    OK(EST("0-\n\n") == ZVU_ESTADO_INVALIDO);
    OK(EST("0X\n") == ZVU_ESTADO_INVALIDO);
    OK(EST("aA\n") == ZVU_ESTADO_INVALIDO);
    OK(zvu_ler_estado("\0\0\0", 3) == ZVU_ESTADO_INVALIDO);

    OK(MOD("") == 0);
    OK(MOD("exposicao=1") == ZVU_MOD_EXPOSICAO);
    OK(MOD("exposicao=1\ntrava_awb=1\nmfnr=1\n") == 7);
    OK(MOD("mfnr=1\nexposicao=0\n") == ZVU_MOD_MFNR);
    OK(MOD("exposicao=1\ntrava_awb=1\nmfnr=1\ndupla=1\n") == 15);
    OK(MOD("exposicao=1\ntrava_awb=1\nmfnr=1\ndupla=1\nvideo=1\nvideo4k=1\n") == 63);
    OK(MOD("dupla=1\nvideo4k=1\n") == (ZVU_MOD_DUPLA | ZVU_MOD_VIDEO_4K));
    OK(MOD("dupla=1\n") == ZVU_MOD_DUPLA);
    OK(MOD("exposicao=1\nexposicao=1\n") == 0);
    OK(MOD("exposicao=1\nwifi_5g=1\n") == 0);
    OK(MOD("exposicao=1\n\n") == 0);
    OK(MOD("\n") == 0);
    OK(MOD("exposicao=2\n") == 0);
    OK(MOD("exposicao=11\n") == 0);
    OK(MOD("exposicao=\n") == 0);
    OK(MOD(" exposicao=1\n") == 0);
    OK(MOD("exposicao=1\r\n") == 0);
    OK(zvu_ler_modulos("exposicao=1", ZVU_TAM_MODULOS) == 0);
    OK(zvu_ler_modulos("", -2) == 0);

    /* Todas as combinações: só ativa com tudo certo. */
    for (int p = 0; p < 2; p++)
        for (int f = 0; f < 2; f++)
            for (int d = 0; d < 2; d++)
                for (int c = ZVU_ESTADO_INVALIDO; c <= 9; c++) {
                    int devia = p && f && !d && c != ZVU_ESTADO_INVALIDO && c < ZVU_MAX_TENTATIVAS;
                    OK((zvu_decidir(p, f, d, c) == ZVU_ATIVAR) == devia);
                }
    OK(zvu_decidir(1, 1, 0, 3) == ZVU_MODO_SEGURO);
    OK(zvu_decidir(1, 1, 0, ZVU_ESTADO_INVALIDO) == ZVU_ESTADO_RUIM);
    printf("%d verificacoes, %d falhas\n", total, falhas);
    return falhas != 0;
}
