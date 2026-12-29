"""Confere, dentro de um backup, se as bibliotecas da câmera são as que os módulos esperam."""
from __future__ import annotations

import hashlib
import tomllib
from pathlib import Path

from .backup import Particao, ler_particoes
from .ext2 import Ext2
from .nucleo import RAIZ


def conferir_bibliotecas(pasta: Path, particao: Particao | None = None,
                         esperado: dict[str, str] | None = None) -> dict[str, str]:
    """Nome -> "igual", "diferente" ou "ausente"."""
    if particao is None:
        particao = next(p for p in ler_particoes() if p.nome == "nflasha15")
    if esperado is None:
        esperado = tomllib.loads((RAIZ / "mapa" / "bibliotecas.toml").read_text(encoding="utf-8"))["sha256"]
    r = dict.fromkeys(esperado, "ausente")
    with (pasta / "nflasha.read1.bin").open("rb") as f:
        fs = Ext2(f, particao.inicio)
        for caminho, inode in fs.arquivos():
            pai, _, nome = caminho.rpartition("/")
            if pai == "lib" and nome in r:
                igual = hashlib.sha256(fs.conteudo(inode)).hexdigest() == esperado[nome]
                r[nome] = "igual" if igual else "diferente"
    return r
