"""Confere, dentro de um backup, se as bibliotecas da câmera são as que os módulos esperam."""
from __future__ import annotations

import hashlib
import re
import tomllib
import zlib
from pathlib import Path

from .backup import Particao, ler_particoes
from .ext2 import Ext2
from .fat import ler_arquivo
from .nucleo import RAIZ

AV_CAM_PA = 0x035C6000  # onde o av-cam.bin fica na memória física
PAGINA_SO_LIGADA = 0x043BB  # tabela que o programa só preenche depois de ligar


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
        nucleo = ler_arquivo(f, sistema.inicio, "av-cam.bin")

    def estado(dados: bytes | None, igual) -> str:
        return "ausente" if dados is None else "igual" if igual(dados) else "diferente"

    return {
        "av-cam.bin": estado(nucleo, lambda d: hashlib.sha256(d).hexdigest() == regra["av_cam_sha256"]),
        "libmpr.so": estado(libmpr, lambda d: all(
            d[t["posicao"]:t["posicao"] + len(t["bytes"]) // 2] == bytes.fromhex(t["bytes"])
            for t in regra["libmpr.so"])),
    }


def ler_tabela_video(nome: str) -> list[tuple[int, bytes, bytes]]:
    """Pontos de nucleo/<nome>: endereço físico, bytes de fábrica, bytes novos."""
    texto = (RAIZ / "nucleo" / nome).read_text(encoding="utf-8").split("] = {", 1)[1]
    pontos = []
    for m in re.finditer(r"\{ (0x\w{8}), (\d+),\s*\{([^}]*)\},\s*\{([^}]*)\} \}", texto):
        a, b = (bytes(int(x, 16) for x in m[k].split(",")) for k in (3, 4))
        if not len(a) == len(b) == int(m[2]):
            raise ValueError(f"{nome}: tamanho errado em {m[1]}")
        pontos.append((int(m[1], 16), a, b))
    return pontos


def conferir_video(nucleo: bytes, nome: str) -> tuple[int, int, list[int]]:
    """Quantos pontos têm os bytes de fábrica, quantos só existem com a câmera ligada, e os diferentes."""
    certos, so_ligada, ruins = 0, 0, []
    for pa, antes, _ in ler_tabela_video(nome):
        i = pa - AV_CAM_PA
        if pa >> 12 == PAGINA_SO_LIGADA:
            so_ligada += 1
        elif nucleo[i:i + len(antes)] == antes:
            certos += 1
        else:
            ruins.append(pa)
    return certos, so_ligada, ruins


def ler_av_cam(pasta: Path) -> bytes | None:
    sistema = next(p for p in ler_particoes() if p.nome == "nflasha3")
    with (pasta / "nflasha.read1.bin").open("rb") as f:
        return ler_arquivo(f, sistema.inicio, "av-cam.bin")


def gerar_impressoes(pasta: Path) -> str:
    """Cabeçalho C com a soma dos 32 primeiros bytes de cada função interna usada.

    Só somas: nenhum trecho de código da Sony sai do backup.
    """
    regra = regra_dupla()
    sistema = next(p for p in ler_particoes() if p.nome == "nflasha3")
    with (pasta / "nflasha.read1.bin").open("rb") as f:
        nucleo = ler_arquivo(f, sistema.inicio, "av-cam.bin")
    if nucleo is None or hashlib.sha256(nucleo).hexdigest() != regra["av_cam_sha256"]:
        raise ValueError("av-cam.bin ausente ou diferente do esperado")
    return texto_impressoes(nucleo, regra["base"], regra["funcoes"])


def regra_botao() -> dict[str, list[int]]:
    return tomllib.loads((RAIZ / "mapa" / "botao_dupla.toml").read_text(encoding="utf-8"))


def gerar_impressoes_lib(pasta: Path) -> str:
    regra = regra_botao()
    usr = next(p for p in ler_particoes() if p.nome == "nflasha15")
    with (pasta / "nflasha.read1.bin").open("rb") as f:
        fs = Ext2(f, usr.inicio)
        libs = {c[4:]: fs.conteudo(i) for c, i in fs.arquivos() if c[:4] == "lib/" and c[4:] in regra}
    return texto_impressoes_lib(libs, regra)


def texto_impressoes_lib(libs: dict[str, bytes], regra: dict[str, list[int]]) -> str:
    linhas = []
    for n, (nome, posicoes) in enumerate(regra.items()):
        for p in posicoes:
            inicio = p & ~1
            trecho = libs.get(nome, b"")[inicio:inicio + 16]
            if len(trecho) != 16 or not any(trecho):
                raise ValueError(f"ponto ausente ou vazio em {nome}: {p:#x}")
            linhas.append(f"    {{ {n}u, {p:#010x}u, {zlib.crc32(trecho):#010x}u }},")
    return ("/* Gerado por: python -m zvu_check impressoes */\n"
            "static const ImpressaoLib impressoes_lib[] = {\n" + "\n".join(linhas) +
            f"\n}};\n#define N_IMPRESSOES_LIB {len(linhas)}u\n")


def texto_impressoes(nucleo: bytes, base: int, funcoes: list[int]) -> str:
    linhas = []
    for e in funcoes:
        trecho = nucleo[e - base:e - base + 32]
        if e < base or len(trecho) != 32 or not any(trecho):
            raise ValueError(f"função fora do arquivo ou vazia: {e:#x}")
        linhas.append(f"    {{ {e:#010x}u, {zlib.crc32(trecho):#010x}u }},")
    return ("/* Gerado por: python -m zvu_check impressoes */\n"
            "static const Impressao impressoes[] = {\n" + "\n".join(linhas) +
            f"\n}};\n#define N_IMPRESSOES {len(linhas)}u\n")
