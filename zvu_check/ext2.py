"""Leitor mínimo de ext2, só leitura, para abrir a partição /usr de um backup."""
from __future__ import annotations

import struct
from collections.abc import Iterator
from typing import BinaryIO

PASTA, ARQUIVO = 0x4000, 0x8000
MAXIMO = 64 * 1024 * 1024


class Ext2:
    def __init__(self, f: BinaryIO, inicio: int = 0):
        self.f, self.inicio = f, inicio
        s = self._ler(1024, 264)
        if struct.unpack_from("<H", s, 56)[0] != 0xEF53:
            raise ValueError("não é um sistema de arquivos ext2")
        prim, logb = struct.unpack_from("<II", s, 20)
        self.inodes, self.por_grupo = struct.unpack_from("<I", s, 0)[0], struct.unpack_from("<I", s, 40)[0]
        rev = struct.unpack_from("<I", s, 76)[0]
        self.tam_inode = struct.unpack_from("<H", s, 88)[0] if rev else 128
        # 0x2 = tipo do arquivo na pasta. Qualquer outro recurso exige outro leitor.
        if rev and struct.unpack_from("<I", s, 96)[0] & ~0x2:
            raise ValueError("ext2 com recursos não suportados")
        if logb > 2 or not self.por_grupo or self.tam_inode < 128:
            raise ValueError("ext2 com cabeçalho inválido")
        self.bloco = 1024 << logb
        self.grupos = (prim + 1) * self.bloco

    def _ler(self, pos: int, n: int) -> bytes:
        self.f.seek(self.inicio + pos)
        b = self.f.read(n)
        if len(b) != n:
            raise ValueError("imagem ext2 truncada")
        return b

    def _inode(self, n: int) -> bytes:
        if not 0 < n <= self.inodes:
            raise ValueError(f"inode inválido: {n}")
        g, i = divmod(n - 1, self.por_grupo)
        tabela = struct.unpack("<I", self._ler(self.grupos + 32 * g + 8, 4))[0]
        return self._ler(tabela * self.bloco + i * self.tam_inode, 128)

    def _blocos(self, p: int, nivel: int) -> Iterator[int]:
        if not nivel:
            yield p
        elif not p:
            yield from (0 for _ in range((self.bloco // 4) ** nivel))
        else:
            for q in struct.unpack(f"<{self.bloco // 4}I", self._ler(p * self.bloco, self.bloco)):
                yield from self._blocos(q, nivel - 1)

    def _dados(self, no: bytes) -> bytes:
        tam = struct.unpack_from("<I", no, 4)[0]
        if tam > MAXIMO:
            raise ValueError("arquivo grande demais")
        pts = struct.unpack_from("<15I", no, 40)
        partes, falta = [], tam
        for p, nivel in [(p, 0) for p in pts[:12]] + [(pts[12], 1), (pts[13], 2), (pts[14], 3)]:
            if falta <= 0:
                break
            for b in self._blocos(p, nivel):
                partes.append(self._ler(b * self.bloco, self.bloco) if b else bytes(self.bloco))
                falta -= self.bloco
                if falta <= 0:
                    break
        return b"".join(partes)[:tam]

    def arquivos(self) -> Iterator[tuple[str, int]]:
        """(caminho, inode) de cada arquivo comum. Não segue atalhos."""
        fila, vistas = [("", 2)], {2}
        while fila:
            base, n = fila.pop()
            d, pos = self._dados(self._inode(n)), 0
            while pos + 8 <= len(d):
                i, passo, tn = struct.unpack_from("<IHB", d, pos)
                if passo < 8 + tn or pos + passo > len(d):
                    raise ValueError(f"pasta corrompida: /{base}")
                nome = d[pos + 8:pos + 8 + tn].decode("utf-8", "replace")
                pos += passo
                if not i or nome in (".", ".."):
                    continue
                tipo = struct.unpack_from("<H", self._inode(i))[0] & 0xF000
                if tipo == PASTA and i not in vistas:
                    vistas.add(i)
                    fila.append((f"{base}{nome}/", i))
                elif tipo == ARQUIVO:
                    yield base + nome, i

    def conteudo(self, inode: int) -> bytes:
        return self._dados(self._inode(inode))
