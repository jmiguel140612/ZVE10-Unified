/* SPDX-License-Identifier: GPL-3.0-or-later
 * Decisão de partida: lógica pura, sem acesso ao sistema. Testada no PC. */
#ifndef ZVU_DECISAO_H
#define ZVU_DECISAO_H

#define ZVU_MAX_TENTATIVAS 3
#define ZVU_FIRMWARE "30110_06.2026060501"

enum { ZVU_CONTADOR_AUSENTE = -1, ZVU_CONTADOR_INVALIDO = -2 };

enum zvu_decisao {
    ZVU_ATIVAR = 0,
    ZVU_OUTRO_PROCESSO,
    ZVU_OUTRO_FIRMWARE,
    ZVU_DESLIGADO,
    ZVU_CONTADOR_RUIM,
    ZVU_MODO_SEGURO
};

/* Caminho do executável termina no nome exato "im.elf". */
int zvu_e_processo_principal(const char *caminho, long n);
/* Conteúdo de /version.txt é exatamente o firmware 2.03, com ou sem quebra de linha. */
int zvu_e_firmware_suportado(const char *texto, long n);
/* "0" a "9", com ou sem quebra de linha. Qualquer outra coisa é inválida. */
int zvu_ler_contador(const char *texto, long n);
enum zvu_decisao zvu_decidir(int processo_ok, int firmware_ok, int desligado, int contador);

#endif
