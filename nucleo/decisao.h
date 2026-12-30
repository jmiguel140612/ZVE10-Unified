/* SPDX-License-Identifier: GPL-3.0-or-later
 * Decisão de partida: lógica pura, sem acesso ao sistema. Testada no PC. */
#ifndef ZVU_DECISAO_H
#define ZVU_DECISAO_H

#define ZVU_MAX_TENTATIVAS 3
#define ZVU_FIRMWARE "30110_06.2026060501"

/* Arquivo de estado: 3 bytes fixos, criado pelo instalador como "0-\n".
 * 1º: partidas seguidas sem confirmação. 2º: '-' novo, 'A' ativo, 'S' saudável. */
#define ZVU_TAM_ESTADO 3
#define ZVU_ESTADO_INVALIDO (-1)

enum zvu_decisao {
    ZVU_ATIVAR = 0,
    ZVU_OUTRO_PROCESSO,
    ZVU_OUTRO_FIRMWARE,
    ZVU_DESLIGADO,
    ZVU_ESTADO_RUIM,
    ZVU_MODO_SEGURO
};

/* Caminho do executável termina no nome exato "im.elf". */
int zvu_e_processo_principal(const char *caminho, long n);
/* Conteúdo de /version.txt é exatamente o firmware 2.03, com ou sem quebra de linha. */
int zvu_e_firmware_suportado(const char *texto, long n);
/* Devolve o contador, ou ZVU_ESTADO_INVALIDO se o arquivo não tiver o formato exato. */
int zvu_ler_estado(const char *texto, long n);

/* Módulos opcionais, um por linha: "exposicao=1". Todos nascem desligados.
 * Qualquer linha desconhecida, repetida ou fora do formato desliga todos. */
#define ZVU_MOD_EXPOSICAO 1u
#define ZVU_MOD_TRAVA_AWB 2u
#define ZVU_MOD_MFNR 4u
#define ZVU_MOD_DUPLA 8u
/* Liberam as linhas de vídeo 4:2:2 na aba. HD troca código do processador de imagem;
 * 4K troca só tabelas do codificador. */
#define ZVU_MOD_VIDEO 16u
#define ZVU_MOD_VIDEO_4K 32u
#define ZVU_TAM_MODULOS 64
unsigned zvu_ler_modulos(const char *texto, long n);

enum zvu_decisao zvu_decidir(int processo_ok, int firmware_ok, int desligado, int contador);

#endif
