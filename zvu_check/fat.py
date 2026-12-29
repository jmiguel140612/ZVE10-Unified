"""Leitor mínimo de FAT12/16/32, só leitura: um arquivo pelo caminho."""
from __future__ import annotations

import struct
from typing import BinaryIO

MAXIMO = 64 * 1024 * 1024


def ler_arquivo(f: BinaryIO, inicio: int, caminho: str) -> bytes | None:
    """Conteúdo do arquivo, ou None se ele não existe. Cada nome precisa caber em 8.3."""
    def ler(pos: int, n: int) -> bytes:
        f.seek(inicio + pos)
        b = f.read(n)
        if len(b) != n:
            raise ValueError("imagem FAT truncada")
        return b

    s = ler(0, 512)
    setor, por_grupo, reservados, fats, raiz = struct.unpack_from("<HBHBH", s, 11)
    total = struct.unpack_from("<H", s, 19)[0] or struct.unpack_from("<I", s, 32)[0]
    por_fat = struct.unpack_from("<H", s, 22)[0] or struct.unpack_from("<I", s, 36)[0]
    if (s[510:] != b"\x55\xaa" or setor not in (512, 1024, 2048, 4096) or not por_grupo
            or not reservados or not fats or not por_fat):
        raise ValueError("não é um sistema de arquivos FAT")
    ini_raiz = (reservados + fats * por_fat) * setor
    ini_dados = ini_raiz + -(-raiz * 32 // setor) * setor
    grupos = (total * setor - ini_dados) // (por_grupo * setor)
    bits = 12 if grupos < 4085 else 16 if grupos < 65525 else 32
    tabela = ler(reservados * setor, por_fat * setor)
    if grupos <= 0 or len(tabela) * 8 < (grupos + 2) * bits:
        raise ValueError("FAT com cabeçalho inválido")

    def proximo(n: int) -> int:
        if bits == 12:
            v = struct.unpack_from("<H", tabela, n * 3 // 2)[0]
            return v >> 4 if n & 1 else v & 0xFFF
        if bits == 16:
            return struct.unpack_from("<H", tabela, n * 2)[0]
        return struct.unpack_from("<I", tabela, n * 4)[0] & 0x0FFFFFFF

    def cadeia(n: int, tamanho: int | None) -> bytes:
        partes, lido = [], 0
        while tamanho is None or lido < tamanho:
            if tamanho is None and n >= (1 << min(bits, 28)) - 8:
                break
            if not 2 <= n < grupos + 2:
                raise ValueError("cadeia FAT corrompida")
            partes.append(ler(ini_dados + (n - 2) * por_grupo * setor, por_grupo * setor))
            lido += len(partes[-1])
            if lido > MAXIMO + por_grupo * setor:
                raise ValueError("arquivo grande demais ou cadeia FAT em laço")
            n = proximo(n)
        return b"".join(partes)[:tamanho]

    if bits == 32:
        pasta = cadeia(struct.unpack_from("<I", s, 44)[0], None)
    else:
        pasta = ler(ini_raiz, raiz * 32)
    *pastas, arquivo = caminho.split("/")
    for nome in pastas:
        if (achado := _procurar(pasta, nome, True)) is None:
            return None
        pasta = cadeia(achado[0], None)
    if (achado := _procurar(pasta, arquivo, False)) is None:
        return None
    if achado[1] > MAXIMO:
        raise ValueError("arquivo grande demais")
    return cadeia(*achado)


def _procurar(pasta: bytes, nome: str, quer_pasta: bool) -> tuple[int, int] | None:
    """(primeiro grupo, tamanho)"""
    base, _, ext = nome.upper().partition(".")
    curto = f"{base:<8}{ext:<3}".encode("ascii")
    for p in range(0, len(pasta), 32):
        e = pasta[p:p + 32]
        if e[0] == 0:
            break
        # 0x08 = rótulo do volume ou pedaço de nome longo; 0x10 = pasta.
        if e[:11] == curto and e[11] & 0x18 == (0x10 if quer_pasta else 0):
            alto, baixo, tam = struct.unpack("<H4xHI", e[20:32])
            return alto << 16 | baixo, tam
    return None
