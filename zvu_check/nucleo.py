"""Leitura dos manifestos e detecção de conflitos."""
from __future__ import annotations

import json
import tomllib
from dataclasses import dataclass, field
from itertools import combinations
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
NIVEIS = {"A", "B", "C", "D"}
OBRIGATORIOS = {"id", "nome", "nivel", "experimental", "firmware", "origem", "fonte"}
OPCIONAIS = {"bloqueado", "exclui", "avisos", "recursos_exclusivos",
             "recursos_compartilhados", "altera"}
CAMPOS_ALTERA = {"alvo", "endereco", "tamanho", "original", "novo"}
# Faixa física do av-cam.bin mais a área de dados que os projetos usam.
AVCAM = range(0x035C6000, 0x04800000)


class ManifestoInvalido(ValueError):
    pass


@dataclass(frozen=True)
class Trecho:
    alvo: str
    inicio: int
    tamanho: int

    @property
    def fim(self) -> int:
        return self.inicio + self.tamanho

    def sobrepoe(self, outro: Trecho) -> bool:
        return (self.alvo == outro.alvo and self.inicio < outro.fim
                and outro.inicio < self.fim)


@dataclass(frozen=True)
class Modulo:
    id: str
    nome: str
    nivel: str
    experimental: bool
    firmware: tuple[str, ...]
    trechos: tuple[Trecho, ...] = ()
    exclusivos: frozenset[str] = frozenset()
    compartilhados: frozenset[str] = frozenset()
    exclui: frozenset[str] = frozenset()
    bloqueado: str = ""
    avisos: tuple[str, ...] = ()


@dataclass(frozen=True)
class Achado:
    grave: bool
    regra: str
    modulos: tuple[str, ...]
    texto: str


@dataclass
class Resultado:
    achados: list[Achado] = field(default_factory=list)

    @property
    def aprovado(self) -> bool:
        return not any(a.grave for a in self.achados)


def _exigir(ok: bool, texto: str) -> None:
    if not ok:
        raise ManifestoInvalido(texto)


def _lista_de_textos(d: dict, campo: str, onde: str) -> list[str]:
    v = d.get(campo, [])
    _exigir(isinstance(v, list) and all(isinstance(x, str) and x for x in v),
            f"{onde}: {campo} deve ser lista de textos")
    return v


def _trecho(d: dict, onde: str) -> Trecho:
    _exigir(not d.keys() - CAMPOS_ALTERA,
            f"{onde}: campo desconhecido em altera: {sorted(d.keys() - CAMPOS_ALTERA)}")
    alvo, ini, tam = d.get("alvo", "av-cam"), d.get("endereco"), d.get("tamanho")
    _exigir(isinstance(alvo, str) and alvo != "", f"{onde}: alvo inválido")
    _exigir(type(ini) is int and ini >= 0, f"{onde}: endereço inválido")
    _exigir(type(tam) is int and tam > 0, f"{onde}: tamanho inválido em 0x{ini:08X}")
    if alvo == "av-cam":
        _exigir(ini in AVCAM and ini + tam <= AVCAM.stop,
                f"{onde}: 0x{ini:08X} fora da faixa do av-cam")
    _exigir(("original" in d) == ("novo" in d),
            f"{onde}: 0x{ini:08X} precisa de original e novo, ou de nenhum")
    for campo in ("original", "novo"):
        if campo in d:
            try:
                n = len(bytes.fromhex(d[campo]))
            except (TypeError, ValueError):
                raise ManifestoInvalido(f"{onde}: {campo} não é hexadecimal") from None
            _exigir(n == tam, f"{onde}: {campo} em 0x{ini:08X} tem {n} bytes, esperado {tam}")
    return Trecho(alvo, ini, tam)


def ler_modulo(caminho: Path) -> Modulo:
    onde = caminho.name
    try:
        d = tomllib.loads(caminho.read_text(encoding="utf-8"))
    except tomllib.TOMLDecodeError as e:
        raise ManifestoInvalido(f"{onde}: TOML inválido: {e}") from None
    _exigir(not OBRIGATORIOS - d.keys(), f"{onde}: falta {sorted(OBRIGATORIOS - d.keys())}")
    extra = d.keys() - OBRIGATORIOS - OPCIONAIS
    _exigir(not extra, f"{onde}: campo desconhecido {sorted(extra)}")
    for campo in ("id", "nome", "nivel", "origem", "fonte"):
        _exigir(isinstance(d[campo], str) and d[campo] != "", f"{onde}: {campo} inválido")
    _exigir(d["id"] == caminho.stem, f"{onde}: id difere do nome do arquivo")
    _exigir(d["nivel"] in NIVEIS, f"{onde}: nível {d['nivel']!r} inválido")
    _exigir(isinstance(d["experimental"], bool), f"{onde}: experimental deve ser true ou false")
    _exigir(isinstance(d.get("bloqueado", ""), str), f"{onde}: bloqueado deve ser texto")
    firmware = _lista_de_textos(d, "firmware", onde)
    _exigir(bool(firmware), f"{onde}: firmware vazio")
    altera = d.get("altera", [])
    _exigir(isinstance(altera, list) and all(isinstance(t, dict) for t in altera),
            f"{onde}: altera deve ser lista de tabelas")
    trechos = tuple(_trecho(t, onde) for t in altera)
    for a, b in combinations(trechos, 2):
        _exigir(not a.sobrepoe(b),
                f"{onde}: trechos 0x{a.inicio:08X} e 0x{b.inicio:08X} se sobrepõem")
    return Modulo(
        id=d["id"], nome=d["nome"], nivel=d["nivel"], experimental=d["experimental"],
        firmware=tuple(firmware), trechos=trechos,
        exclusivos=frozenset(_lista_de_textos(d, "recursos_exclusivos", onde)),
        compartilhados=frozenset(_lista_de_textos(d, "recursos_compartilhados", onde)),
        exclui=frozenset(_lista_de_textos(d, "exclui", onde)),
        bloqueado=d.get("bloqueado", ""), avisos=tuple(_lista_de_textos(d, "avisos", onde)))


def ler_modulos(pasta: Path = RAIZ / "modulos") -> dict[str, Modulo]:
    mods = {m.id: m for m in map(ler_modulo, sorted(pasta.glob("*.toml")))}
    _exigir(bool(mods), f"nenhum manifesto em {pasta}")
    for m in mods.values():
        _exigir(not m.exclui - mods.keys(),
                f"{m.id}: exclui módulo inexistente {sorted(m.exclui - mods.keys())}")
    return mods


def comparar(a: Modulo, b: Modulo) -> list[Achado]:
    par, achados = (a.id, b.id), []
    pares = [(x, y) for x in a.trechos for y in b.trechos if x.sobrepoe(y)]
    if pares:
        x, y = pares[0]
        achados.append(Achado(True, "bytes", par,
            f"{len(pares)} sobreposição(ões) de escrita; a primeira em {x.alvo} "
            f"0x{max(x.inicio, y.inicio):08X}"))
    donos = (a.exclusivos & (b.exclusivos | b.compartilhados)) | (b.exclusivos & a.compartilhados)
    if donos:
        achados.append(Achado(True, "dono", par, "disputam " + ", ".join(sorted(donos))))
    if b.id in a.exclui or a.id in b.exclui:
        achados.append(Achado(True, "exclui", par, "combinação proibida no manifesto"))
    comuns = a.compartilhados & b.compartilhados
    if comuns:
        achados.append(Achado(False, "compartilhado", par,
            "mexem em " + ", ".join(sorted(comuns)) + "; exige teste próprio"))
    return achados


def verificar(mods: dict[str, Modulo], ids: list[str], firmware: str) -> Resultado:
    r = Resultado()
    ids = list(dict.fromkeys(ids))
    desconhecidos = [i for i in ids if i not in mods]
    if desconhecidos:
        raise KeyError("módulo desconhecido: " + ", ".join(desconhecidos))
    escolhidos = [mods[i] for i in ids]
    for m in escolhidos:
        if firmware not in m.firmware:
            r.achados.append(Achado(True, "firmware", (m.id,), f"não declara suporte ao {firmware}"))
        if m.bloqueado:
            r.achados.append(Achado(True, "bloqueado", (m.id,), m.bloqueado))
        r.achados += [Achado(False, "aviso", (m.id,), t) for t in m.avisos]
    exp = tuple(m.id for m in escolhidos if m.experimental)
    if len(exp) > 1:
        r.achados.append(Achado(True, "experimental", exp, "só um recurso experimental por vez"))
    for a, b in combinations(escolhidos, 2):
        r.achados += comparar(a, b)
    return r


def ler_mapa(caminho: Path = RAIZ / "mapa" / "projetos.json") -> dict:
    return json.loads(caminho.read_text(encoding="utf-8"))


def comparar_projetos(mapa: dict, a: str, b: str) -> dict[str, list[str]]:
    """Itens citados pelos dois projetos, por categoria."""
    pa, pb = mapa["projetos"][a], mapa["projetos"][b]
    return {c: sorted(set(pa[c]) & set(pb[c])) for c in mapa["categorias"]}
