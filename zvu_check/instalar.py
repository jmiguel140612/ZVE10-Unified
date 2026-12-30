"""Sequência de instalação e remoção do núcleo, com conferência e volta automática.

Não há ligação com câmera real aqui. A sequência fala com um objeto `Camera`; o
único que existe é o simulado, em memória. Fontes do procedimento:
nolan2628/ZVE10-Plugin@0a875f7 (tools/probe_zve10_runtime.py) e a análise do
iniciador em cokeenet/zve10-re, usada só como leitura. Nada foi testado em câmera.
"""
from __future__ import annotations

import zlib
from collections.abc import Callable
from pathlib import Path
from typing import Protocol

from .backup import ler_particoes
from .elf import checar
from .ext2 import Ext2
from .fat import ler_arquivo

FIRMWARE = b"30110_06.2026060501"
LIB, ESTADO = "/setting/zvu/libzvu.so", "/setting/zvu/estado"
MODULOS, DESLIGADO = "/setting/zvu/modulos", "/setting/zvu/DESLIGADO"
# Só para a dupla exposição; o núcleo os lê quando a função é ligada, nunca na partida.
MOTOR, MISTURA = "/setting/zvu/zvu_dupla.ko", "/setting/zvu/mistura.bin"
AJUSTES, AJUSTES_INICIAIS = "/setting/zvu/ajustes", b"10000\n"  # ver nucleo/mod_ajustes.c
DMODE, PRELOAD, KEMCO = "/setting/mode/dmode", "/setting/mode/preload", "/setting/kemco.txt"
# O iniciador só repassa a lista se ela começar por uma destas bibliotecas de
# depuração da Sony. A mcheckb não existe na câmera, e o carregador a ignora.
PERMITIDA = b"/usr/tool/libmcheckb.so"
VALOR_PRELOAD = PERMITIDA + b":" + LIB.encode()
MISTURA_TAM, MISTURA_CRC = 17284, 0x5939BAC7  # os de nucleo/dupla/plataforma.h
OUTROS = ("/etc/ld.so.preload", "/log/libzve10plugin.so", "/setting/zvc/zvc_boot.elf")


class Camera(Protocol):
    def ler(self, caminho: str) -> bytes | None: ...
    def gravar(self, caminho: str, dados: bytes) -> None: ...
    def trocar_byte(self, caminho: str, posicao: int, valor: int) -> None: ...
    def apagar(self, caminho: str) -> None: ...
    def change_mode(self, modo: str, valor: bytes = b"") -> None:
        """Programa da própria Sony que grava dmode e preload."""


class Recusado(Exception):
    """Nada foi alterado."""


class Falhou(Exception):
    """A instalação falhou e tudo foi desfeito e conferido."""


class NaoDesligue(Exception):
    """A câmera ficou num estado que pode não ligar. Corrigir antes de desligar."""


def posicao_warm(kemco: bytes | None) -> int:
    """Posição do único dígito de warm.mode."""
    linhas = [] if kemco is None else kemco.splitlines(keepends=True)
    achados, pos = [], 0
    for linha in linhas:
        if linha.startswith(b"warm.mode="):
            achados.append((pos + 10, linha[10:].rstrip(b"\r\n")))
        pos += len(linha)
    if len(achados) != 1 or achados[0][1] not in (b"0", b"2"):
        raise ValueError("kemco.txt sem um warm.mode reconhecido")
    return achados[0][0]


def examinar(cam: Camera, lib: bytes) -> list[str]:
    """Motivos para não instalar. Só lê."""
    p = [f"binário: {x}" for x in checar(lib)]
    if (cam.ler("/version.txt") or b"").strip() != FIRMWARE:
        p.append("firmware diferente do 2.03 suportado")
    if cam.ler(DMODE) != b"3\n":
        p.append("modo de partida não é o de fábrica")
    if cam.ler(PRELOAD):
        p.append("já existe uma biblioteca configurada na partida")
    try:
        posicao_warm(cam.ler(KEMCO))
    except ValueError as e:
        p.append(str(e))
    p += [f"outro projeto instalado: {c}" for c in OUTROS if cam.ler(c)]
    if any(cam.ler(c) is not None for c in (LIB, ESTADO, MODULOS, DESLIGADO, MOTOR, MISTURA, AJUSTES)):
        p.append("restos de uma instalação anterior em /setting/zvu")
    return p


def problemas_dupla(motor: bytes, mistura: bytes) -> list[str]:
    """As mesmas conferências que a câmera fará, antes de copiar."""
    p = []
    if motor[-8:-4] != b"ZVU1" or motor[-4:] != zlib.crc32(motor[:-8]).to_bytes(4, "little"):
        p.append("zvu_dupla.ko cortado ou alterado")
    if len(mistura) != MISTURA_TAM or zlib.crc32(mistura) != MISTURA_CRC:
        p.append("mistura.bin não é o programa esperado")
    return p


def _conferido(cam: Camera, caminho: str, dados: bytes | None) -> None:
    if cam.ler(caminho) != dados:
        raise OSError(f"conferência falhou em {caminho}")


def _por(cam: Camera, caminho: str, dados: bytes | None) -> None:
    if cam.ler(caminho) == dados:
        return
    if dados is None:
        cam.apagar(caminho)
    else:
        cam.gravar(caminho, dados)
    _conferido(cam, caminho, dados)


def instalar(cam: Camera, lib: bytes, guardar: Callable[[dict[str, bytes | None]], None],
             modulos: bytes | None = None, dupla: tuple[bytes, bytes] | None = None) -> None:
    """`guardar` salva os originais no computador e deve falhar se não conseguir."""
    if p := examinar(cam, lib) + (problemas_dupla(*dupla) if dupla else []):
        raise Recusado("; ".join(p))
    originais = {c: cam.ler(c) for c in (DMODE, PRELOAD, KEMCO)}
    try:
        guardar(dict(originais))
    except OSError as e:
        raise Recusado(f"não consegui guardar os originais: {e}") from e
    try:
        _por(cam, LIB, lib)
        _por(cam, ESTADO, b"0-\n")
        if dupla:
            _por(cam, MOTOR, dupla[0])
            _por(cam, MISTURA, dupla[1])
        _por(cam, AJUSTES, AJUSTES_INICIAIS)
        _por(cam, MODULOS, modulos)
        cam.change_mode("p", VALOR_PRELOAD)
        _conferido(cam, PRELOAD, VALOR_PRELOAD)
        _conferido(cam, DMODE, b"3p\n")
        # Por último: enquanto warm.mode for 2, a partida rápida ignora o resto.
        kemco = originais[KEMCO]
        pos = posicao_warm(kemco)
        if kemco[pos:pos + 1] != b"0":
            cam.trocar_byte(KEMCO, pos, ord("0"))
        _conferido(cam, KEMCO, kemco[:pos] + b"0" + kemco[pos + 1:])
    except OSError as e:
        desinstalar(cam, originais)
        raise Falhou(str(e)) from e


def desinstalar(cam: Camera, originais: dict[str, bytes | None]) -> None:
    """Volta aos bytes de fábrica. Pode ser repetido e serve após uma interrupção."""
    if originais[DMODE] != b"3\n":
        raise ValueError("os originais guardados não são de fábrica")
    try:
        for tentativa in range(3):
            try:
                if cam.ler(DMODE) != b"3\n":
                    if tentativa == 0:
                        cam.change_mode("3")
                    else:
                        cam.gravar(DMODE, b"3\n")
                _conferido(cam, DMODE, b"3\n")
                break
            except OSError:
                if tentativa == 2:
                    raise
        for _ in range(2):
            try:
                _por(cam, KEMCO, originais[KEMCO])
                break
            except OSError as e:
                erro = e
        else:
            raise erro
    except OSError as e:
        raise NaoDesligue(f"{e}. Mantenha a câmera ligada e repita a remoção") from e
    # Daqui em diante nada disso é lido na partida.
    for c, dados in ((PRELOAD, originais[PRELOAD]), (LIB, None), (ESTADO, None),
                     (MODULOS, None), (DESLIGADO, None), (MOTOR, None), (MISTURA, None), (AJUSTES, None)):
        _por(cam, c, dados)


class CameraSimulada:
    """Arquivos em memória e um modelo da partida segundo os relatos dos projetos."""

    def __init__(self, arquivos: dict[str, bytes]):
        self.arquivos = dict(arquivos)

    def ler(self, caminho):
        return self.arquivos.get(caminho)

    def gravar(self, caminho, dados):
        self.arquivos[caminho] = dados

    def trocar_byte(self, caminho, posicao, valor):
        b = bytearray(self.arquivos[caminho])
        b[posicao] = valor
        self.arquivos[caminho] = bytes(b)

    def apagar(self, caminho):
        self.arquivos.pop(caminho, None)

    def change_mode(self, modo, valor=b""):
        if modo == "p":
            self.gravar(PRELOAD, valor)
            self.gravar(DMODE, b"3p\n")
        else:
            self.gravar(DMODE, b"3\n")

    def ligar(self, lib_boa: bytes) -> str:
        """"normal", "nucleo" ou "nao liga". Supõe sempre a partida completa, o pior caso."""
        try:
            posicao_warm(self.ler(KEMCO))
        except ValueError:
            return "nao liga"
        if self.ler(DMODE) == b"3\n":
            return "normal"
        if self.ler(DMODE) != b"3p\n":
            return "nao liga"
        lista = self.ler(PRELOAD) or b""
        if not lista.startswith(PERMITIDA) or LIB.encode() not in lista.replace(b" ", b":").split(b":"):
            return "normal"
        lib = self.ler(LIB)
        return "normal" if lib is None else "nucleo" if lib == lib_boa else "nao liga"


def camera_do_backup(pasta: Path) -> CameraSimulada:
    """Monta a câmera simulada com os arquivos de partida reais de um backup."""
    ps = {p.nome: p.inicio for p in ler_particoes()}
    arquivos = {}
    with (pasta / "nflasha.read1.bin").open("rb") as f:
        raiz = Ext2(f, ps["nflasha7"])
        for caminho, inode in raiz.arquivos():
            if caminho == "version.txt":
                arquivos["/version.txt"] = raiz.conteudo(inode)
        for c in (DMODE, PRELOAD, KEMCO, ESTADO, MODULOS):
            if (b := ler_arquivo(f, ps["nflasha2"], c.removeprefix("/setting/"))) is not None:
                arquivos[c] = b
    return CameraSimulada(arquivos)


def ensaiar(cam: CameraSimulada, lib: bytes) -> None:
    """Instala, liga e remove na câmera simulada. Levanta exceção se algo não fechar."""
    antes, guardado = dict(cam.arquivos), {}
    instalar(cam, lib, guardado.update)
    if cam.ligar(lib) != "nucleo":
        raise Falhou("instalado, mas a partida simulada não carregou o núcleo")
    desinstalar(cam, guardado)
    if cam.arquivos != antes or cam.ligar(lib) != "normal":
        raise Falhou("a remoção não devolveu os arquivos originais")
