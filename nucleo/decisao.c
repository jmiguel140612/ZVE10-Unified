/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "decisao.h"

static int iguais(const char *a, const char *b, long n)
{
    for (long i = 0; i < n; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

int zvu_e_processo_principal(const char *caminho, long n)
{
    static const char nome[] = "/im.elf";
    const long k = (long)sizeof(nome) - 1;
    return n >= k && iguais(caminho + n - k, nome, k);
}

int zvu_e_firmware_suportado(const char *texto, long n)
{
    static const char fw[] = ZVU_FIRMWARE;
    const long k = (long)sizeof(fw) - 1;
    while (n > k && (texto[n - 1] == '\n' || texto[n - 1] == '\r'))
        n--;
    return n == k && iguais(texto, fw, k);
}

int zvu_ler_estado(const char *texto, long n)
{
    if (n != ZVU_TAM_ESTADO || texto[0] < '0' || texto[0] > '9' || texto[2] != '\n')
        return ZVU_ESTADO_INVALIDO;
    if (texto[1] != '-' && texto[1] != 'A' && texto[1] != 'S')
        return ZVU_ESTADO_INVALIDO;
    return texto[0] - '0';
}

unsigned zvu_ler_modulos(const char *texto, long n)
{
    static const struct { char nome[12]; long tam; unsigned bit; } mods[] = {
        { "exposicao=", 10, ZVU_MOD_EXPOSICAO },
        { "trava_awb=", 10, ZVU_MOD_TRAVA_AWB },
        { "mfnr=", 5, ZVU_MOD_MFNR },
        { "dupla=", 6, ZVU_MOD_DUPLA },
        { "video=", 6, ZVU_MOD_VIDEO },
        { "video4k=", 8, ZVU_MOD_VIDEO_4K },
    };
    unsigned ligados = 0, vistos = 0;
    if (n >= ZVU_TAM_MODULOS)
        return 0;
    for (long i = 0; i < n;) {
        long fim = i;
        while (fim < n && texto[fim] != '\n')
            fim++;
        unsigned bit = 0;
        for (unsigned k = 0; k < sizeof(mods) / sizeof(mods[0]); k++)
            if (fim - i == mods[k].tam + 1 && iguais(texto + i, mods[k].nome, mods[k].tam))
                bit = mods[k].bit;
        if (!bit || vistos & bit)
            return 0;
        char v = texto[fim - 1];
        if (v != '0' && v != '1')
            return 0;
        vistos |= bit;
        if (v == '1')
            ligados |= bit;
        i = fim + 1;
    }
    return ligados;
}

enum zvu_decisao zvu_decidir(int processo_ok, int firmware_ok, int desligado, int contador)
{
    if (!processo_ok)
        return ZVU_OUTRO_PROCESSO;
    if (!firmware_ok)
        return ZVU_OUTRO_FIRMWARE;
    if (desligado)
        return ZVU_DESLIGADO;
    if (contador < 0)
        return ZVU_ESTADO_RUIM;
    return contador >= ZVU_MAX_TENTATIVAS ? ZVU_MODO_SEGURO : ZVU_ATIVAR;
}
