"""Confere um backup feito pelo zv-e10-toolkit. Só lê; não acessa a câmera.

O toolkit já confere os próprios arquivos. Este passo é independente e dá um
veredito: duas leituras completas, iguais onde nada deveria mudar, e partições
essenciais que não estão vazias. Aprovado não prova que a restauração funciona.
"""
from __future__ import annotations

import hashlib
import json
import re
from dataclasses import dataclass, field
from pathlib import Path

from .nucleo import RAIZ

BLOCO = 4 * 1024 * 1024
AREAS = ("nflasha", "nflashaB0", "nflashaB1")
ESSENCIAIS = {"nflasha2", "nflasha3", "nflasha5", "nflasha7", "nflasha15"}


@dataclass(frozen=True)
class Particao:
    nome: str
    inicio: int
    tamanho: int
    uso: str
    muda: bool


@dataclass
class Laudo:
    problemas: list[str] = field(default_factory=list)
    avisos: list[str] = field(default_factory=list)
    relatorio: dict = field(default_factory=dict)

    @property
    def aprovado(self) -> bool:
        return not self.problemas


def ler_particoes(caminho: Path = RAIZ / "mapa" / "particoes.tsv") -> list[Particao]:
    ps = []
    for linha in caminho.read_text(encoding="utf-8").splitlines():
        if linha and not linha.startswith("#"):
            nome, ini, tam, uso = linha.split("\t")
            ps.append(Particao(nome, int(ini), int(tam), uso.removesuffix(" muda"),
                               uso.endswith(" muda")))
    fim = 0
    for p in ps:
        if p.inicio < fim or p.tamanho <= 0:
            raise ValueError(f"mapa de partições inválido em {p.nome}")
        fim = p.inicio + p.tamanho
    return ps


def _sha256(caminho: Path) -> str:
    with caminho.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def _comparar(a, b, inicio: int, tamanho: int) -> tuple[str, str, int, bool]:
    """Hashes das duas leituras, bytes diferentes e se a primeira é toda igual (vazia)."""
    a.seek(inicio)
    b.seek(inicio)
    ha, hb = hashlib.sha256(), hashlib.sha256()
    difs, vazio, primeiro, falta = 0, True, b"", tamanho
    while falta:
        x, y = a.read(min(BLOCO, falta)), b.read(min(BLOCO, falta))
        if not x or len(x) != len(y):
            raise ValueError("arquivo terminou antes do esperado")
        ha.update(x)
        hb.update(y)
        primeiro = primeiro or x[:1]
        vazio = vazio and x.count(primeiro) == len(x)
        if x != y:
            difs += sum(p != q for p, q in zip(x, y))
        falta -= len(x)
    return ha.hexdigest(), hb.hexdigest(), difs, vazio


def _onde(a, b, p: Particao) -> str:
    """Em que blocos de 4 KiB da partição estão as diferenças."""
    a.seek(p.inicio)
    b.seek(p.inicio)
    blocos = [i for i in range(0, p.tamanho, 4096) if a.read(4096) != b.read(4096)]
    lista = " ".join(f"{i:#x}" for i in blocos[:12])
    return f"em {len(blocos)} blocos de 4 KiB: {lista}{' ...' if len(blocos) > 12 else ''}"


def _somas(pasta: Path, laudo: Laudo, leituras: tuple[int, ...] = (1, 2)) -> None:
    esperados = {f"{a}.read{n}.bin" for a in AREAS for n in leituras}
    arq = pasta / "SHA256SUMS"
    if not arq.is_file():
        laudo.problemas.append("falta SHA256SUMS")
        return
    somas = {}
    for linha in arq.read_text(encoding="utf-8").splitlines():
        if m := re.fullmatch(r"([0-9a-fA-F]{64})\s+\*?(.+)", linha.strip()):
            somas[m[2]] = m[1].lower()
    for nome in sorted(esperados):
        if nome not in somas:
            laudo.problemas.append(f"{nome} não está em SHA256SUMS")
        elif (pasta / nome).is_file() and _sha256(pasta / nome) != somas[nome]:
            laudo.problemas.append(f"{nome} está corrompido: soma não confere")


def _soma_da_outra(outra: Path, laudo: Laudo) -> None:
    """Sessão que caiu no meio: vale só a leitura da nflasha que o manifesto marca como completa."""
    try:
        leituras = json.loads((outra / "manifest.json").read_text(encoding="utf-8-sig"))["reads"]
        soma = next(x["sha256"] for x in leituras
                    if x["file"] == "nflasha.read1.bin" and x["complete"] is True)
    except (OSError, ValueError, KeyError, TypeError, StopIteration):
        laudo.problemas.append("outra pasta: o manifesto não marca a leitura da nflasha como completa")
        return
    if _sha256(outra / "nflasha.read1.bin") != soma:
        laudo.problemas.append("outra pasta: nflasha.read1.bin está corrompido: soma não confere")


def conferir(pasta: Path, particoes: list[Particao] | None = None, outra: Path | None = None) -> Laudo:
    """Com `outra`, a segunda leitura da nflasha vem de uma sessão anterior, e as
    áreas de partida têm uma leitura só."""
    ps = ler_particoes() if particoes is None else particoes
    laudo = Laudo()
    try:
        manifesto = json.loads((pasta / "manifest.json").read_text(encoding="utf-8-sig"))
        if not (isinstance(manifesto, dict) and manifesto.get("completed") is True):
            laudo.problemas.append("manifest.json não marca o backup como completo")
    except (OSError, ValueError):
        laudo.problemas.append("manifest.json ausente ou ilegível")

    arqs = {(a, n): pasta / f"{a}.read{n}.bin" for a in AREAS for n in (1, 2)}
    if outra is not None:
        if outra.resolve() == pasta.resolve():
            laudo.problemas.append("as duas pastas são a mesma")
            return laudo
        arqs = {(a, n): pasta / f"{a}.read1.bin" for a in AREAS for n in (1, 2)}
        arqs["nflasha", 2] = outra / "nflasha.read1.bin"
    faltam = sorted({p.name for p in arqs.values() if not p.is_file()})
    if faltam:
        laudo.problemas.append("faltam arquivos: " + ", ".join(faltam))
        return laudo
    for a in AREAS:
        t1, t2 = (arqs[a, n].stat().st_size for n in (1, 2))
        if t1 != t2 or not t1 or t1 % 4096:
            laudo.problemas.append(f"{a}: tamanhos inválidos ({t1} e {t2})")
    fim = ps[-1].inicio + ps[-1].tamanho
    total = arqs["nflasha", 1].stat().st_size
    if total < fim:
        laudo.problemas.append(f"nflasha tem {total} bytes; as partições vão até {fim}")
    if laudo.problemas:
        return laudo
    _somas(pasta, laudo, (1, 2) if outra is None else (1,))
    if outra is not None:
        _soma_da_outra(outra, laudo)
        laudo.avisos.append("nflashaB0 e nflashaB1: uma leitura só, sem comparação")

    for a in AREAS[1:]:
        with arqs[a, 1].open("rb") as x, arqs[a, 2].open("rb") as y:
            _, _, difs, vazio = _comparar(x, y, 0, arqs[a, 1].stat().st_size)
        if difs:
            laudo.problemas.append(f"{a}: {difs} bytes diferentes entre as leituras")
        if vazio:
            laudo.avisos.append(f"{a}: área vazia")

    linhas, pos = [], 0
    with arqs["nflasha", 1].open("rb") as x, arqs["nflasha", 2].open("rb") as y:
        for p in ps:
            if p.inicio > pos and _comparar(x, y, pos, p.inicio - pos)[2]:
                laudo.problemas.append(f"diferença fora das partições, antes de {p.nome}")
            h1, h2, difs, vazio = _comparar(x, y, p.inicio, p.tamanho)
            pos = p.inicio + p.tamanho
            linhas.append({"name": p.nome, "offset": p.inicio, "bytes": p.tamanho,
                           "read1_sha256": h1, "read2_sha256": h2, "identical": not difs})
            if difs:
                (laudo.avisos if p.muda else laudo.problemas).append(
                    f"{p.nome} ({p.uso}): {difs} bytes diferentes entre as leituras"
                    + ("; normal com a câmera ligada" if p.muda else "") + "; " + _onde(x, y, p))
            if vazio and p.nome in ESSENCIAIS:
                laudo.problemas.append(f"{p.nome} ({p.uso}): vazia")
        if total > pos and _comparar(x, y, pos, total - pos)[2]:
            laudo.problemas.append("diferença depois da última partição")
        wbi = next((p for p in ps if p.nome == "nflasha5"), None)
        if wbi:
            x.seek(wbi.inicio)
            if not any(x.read(512)):
                laudo.avisos.append("nflasha5: cabeçalho da WBI zerado; inesperado numa câmera "
                                    "que nunca teve plugin")
    # Mesmo formato do zve10_verify.py slices, que restore_rescue.py consome.
    laudo.relatorio = {"read1": arqs["nflasha", 1].name, "read2": arqs["nflasha", 2].name,
                       "partitions": linhas}
    return laudo
