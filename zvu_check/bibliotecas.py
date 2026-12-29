"""Confere, dentro de um backup, se as bibliotecas da câmera são as que os módulos esperam."""
from __future__ import annotations

import hashlib
import tomllib
from pathlib import Path

from .backup import Particao, ler_particoes
from .ext2 import Ext2
from .fat import ler_da_raiz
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


def ler_libmpr(pasta: Path) -> bytes | None:
    usr = next(p for p in ler_particoes() if p.nome == "nflasha15")
    with (pasta / "nflasha.read1.bin").open("rb") as f:
        fs = Ext2(f, usr.inicio)
        return next((fs.conteudo(i) for c, i in fs.arquivos() if c == "lib/libmpr.so"), None)


def regra_dupla(firmware: str = "2.03") -> dict:
    mapa = RAIZ / "mapa"
    r = tomllib.loads((mapa / "dupla_exposicao.toml").read_text(encoding="utf-8"))
    fw = tomllib.loads((mapa / "firmware.toml").read_text(encoding="utf-8"))
    return r | {"av_cam_sha256": fw[firmware]["av_cam_sha256"]}


def conferir_dupla(pasta: Path, sistema: Particao, regra: dict, libmpr: bytes | None) -> dict[str, str]:
    """Confere os pontos internos que a dupla exposição de 24 MP usa."""
    with (pasta / "nflasha.read1.bin").open("rb") as f:
        nucleo = ler_da_raiz(f, sistema.inicio, "av-cam.bin")

    def estado(dados: bytes | None, igual) -> str:
        return "ausente" if dados is None else "igual" if igual(dados) else "diferente"

    return {
        "av-cam.bin": estado(nucleo, lambda d: hashlib.sha256(d).hexdigest() == regra["av_cam_sha256"]),
        "libmpr.so": estado(libmpr, lambda d: all(
            d[t["posicao"]:t["posicao"] + len(t["bytes"]) // 2] == bytes.fromhex(t["bytes"])
            for t in regra["libmpr.so"])),
    }
