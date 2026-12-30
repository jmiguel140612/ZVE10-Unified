"""Checagem estrutural do binário do núcleo.

O caso #59 do ZVE10-Plugin mostrou um binário que passava na verificação de ABI
e derrubava o carregador da câmera (glibc 2.11.2) antes de qualquer proteção.
Aqui a regra é lista fechada: o que não é conhecido e necessário é recusado.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass

PT_LOAD, PT_DYNAMIC, PT_NOTE = 1, 2, 4
PT_GNU_STACK, PT_ARM_EXIDX = 0x6474E551, 0x70000001
SEGMENTOS = {PT_LOAD, PT_DYNAMIC, PT_NOTE, PT_GNU_STACK, PT_ARM_EXIDX}
NOMES_SEG = {3: "PT_INTERP", 7: "PT_TLS", 0x6474E552: "PT_GNU_RELRO"}
X, W = 1, 2

DT_NULL, DT_HASH, DT_STRTAB, DT_SYMTAB = 0, 4, 5, 6
DT_STRSZ, DT_SYMENT, DT_INIT, DT_SONAME = 10, 11, 12, 14
DT_SYMBOLIC, DT_FLAGS, DT_GNU_HASH = 16, 30, 0x6FFFFEF5
DINAMICOS = {DT_HASH, DT_STRTAB, DT_SYMTAB, DT_STRSZ, DT_SYMENT, DT_INIT,
             DT_SONAME, DT_SYMBOLIC, DT_FLAGS, DT_GNU_HASH}
NOMES_DIN = {1: "DT_NEEDED", 2: "DT_PLTRELSZ", 7: "DT_RELA", 13: "DT_FINI", 15: "DT_RPATH",
             17: "DT_REL", 22: "DT_TEXTREL", 23: "DT_JMPREL", 24: "DT_BIND_NOW",
             25: "DT_INIT_ARRAY", 26: "DT_FINI_ARRAY", 29: "DT_RUNPATH",
             0x6FFFFFFB: "DT_FLAGS_1", 0x6FFFFFFE: "DT_VERNEED"}
DF_SYMBOLIC = 2
PAGINA = 0x1000
TAMANHO_MAXIMO = 64 * 1024


@dataclass(frozen=True)
class Seg:
    tipo: int
    off: int
    va: int
    pa: int
    arq: int
    mem: int
    flags: int
    alinha: int


def _dentro(segs: list[Seg], va: int, tam: int, flag: int = 0) -> bool:
    """Trecho inteiro coberto por bytes do arquivo num PT_LOAD com a permissão pedida."""
    return any(s.va <= va and va + tam <= s.va + s.arq and s.flags & flag == flag for s in segs)


def checar(dados: bytes, tamanho_maximo: int = TAMANHO_MAXIMO, ram: bool = False) -> list[str]:
    """Devolve a lista de problemas; vazia quer dizer estrutura aceita.

    ram: versão posta na câmera ligada por ram/entrar.c, que entra pelo e_entry e não por DT_INIT.
    """
    try:
        return _checar(dados, tamanho_maximo, ram)
    except (struct.error, IndexError, ValueError) as e:
        return [f"ELF malformado: {e}"]


def _checar(dados: bytes, tamanho_maximo: int, ram: bool) -> list[str]:
    e: list[str] = []
    if len(dados) < 52 or dados[:7] != b"\x7fELF\x01\x01\x01":
        return ["não é ELF de 32 bits little-endian"]
    if len(dados) > tamanho_maximo:
        e.append(f"{len(dados)} bytes, acima do limite de {tamanho_maximo}")
    (tipo, maq, _, entrada, phoff, _, flags, _, phsz, phn) = struct.unpack_from("<HHIIIIIHHH", dados, 16)
    if (tipo, maq) != (3, 40):
        return e + ["não é biblioteca compartilhada ARM"]
    if flags & 0xFF000000 != 0x05000000:
        e.append(f"não é EABI5 (e_flags 0x{flags:08X})")
    if flags & 0x400:
        e.append("ABI hard-float; a câmera usa soft-float")
    if phsz != 32 or not phn:
        return e + ["cabeçalhos de programa inválidos"]
    segs = [Seg(*struct.unpack_from("<8I", dados, phoff + i * 32)) for i in range(phn)]

    for s in segs:
        if s.tipo not in SEGMENTOS:
            e.append(f"segmento não permitido: {NOMES_SEG.get(s.tipo, hex(s.tipo))}")
        if s.off + s.arq > len(dados):
            e.append(f"segmento {s.tipo:#x} passa do fim do arquivo")
        if s.flags & (W | X) == W | X:
            e.append(f"segmento {s.tipo:#x} gravável e executável")
    pilha = [s for s in segs if s.tipo == PT_GNU_STACK]
    if len(pilha) != 1 or (pilha and pilha[0].flags & X):
        e.append("precisa de um PT_GNU_STACK não executável")

    cargas = [s for s in segs if s.tipo == PT_LOAD]
    if not cargas:
        return e + ["sem PT_LOAD"]
    if cargas[0].va != 0:
        e.append("primeiro PT_LOAD não começa em 0")
    if not (cargas[0].off == 0 and phoff + 32 * phn <= cargas[0].arq):
        e.append("cabeçalhos de programa fora da memória carregada")
    for s in cargas:
        if s.mem < s.arq:
            e.append(f"PT_LOAD 0x{s.va:X}: memória menor que o arquivo")
        if s.alinha < PAGINA or s.alinha & (s.alinha - 1) or (s.va - s.off) % s.alinha:
            e.append(f"PT_LOAD 0x{s.va:X}: alinhamento inválido")
    for a, b in zip(cargas, cargas[1:]):
        if (a.va + a.mem + PAGINA - 1) // PAGINA > b.va // PAGINA:
            e.append(f"PT_LOAD 0x{b.va:X} divide página com o anterior ou está fora de ordem")
    for s in segs:
        if s.tipo not in (PT_LOAD, PT_GNU_STACK) and not any(
                c.va <= s.va and s.va + s.mem <= c.va + c.mem for c in cargas):
            e.append(f"segmento {NOMES_SEG.get(s.tipo, hex(s.tipo))} em 0x{s.va:X} fora de PT_LOAD")

    dins = [s for s in segs if s.tipo == PT_DYNAMIC]
    if len(dins) != 1 or dins[0].arq % 8:
        return e + ["precisa de um PT_DYNAMIC válido"]
    d = dins[0]
    if not _dentro(cargas, d.va, d.arq, W):
        e.append("PT_DYNAMIC fora de memória gravável")
    entradas: dict[int, int] = {}
    fechado = False
    for tag, val in struct.iter_unpack("<II", dados[d.off:d.off + d.arq]):
        if tag == DT_NULL:
            fechado = True
            break
        if tag in entradas:
            e.append(f"entrada dinâmica repetida: {NOMES_DIN.get(tag, hex(tag))}")
        entradas[tag] = val
        if tag not in DINAMICOS:
            e.append(f"entrada dinâmica não permitida: {NOMES_DIN.get(tag, hex(tag))}")
    if not fechado:
        e.append("seção dinâmica sem DT_NULL")
    if entradas.get(DT_FLAGS, 0) & ~DF_SYMBOLIC:
        e.append(f"DT_FLAGS não permitido: 0x{entradas[DT_FLAGS]:X} (0x8 = BIND_NOW)")

    faltam = {DT_HASH, DT_STRTAB, DT_SYMTAB, DT_STRSZ, DT_SYMENT} - entradas.keys()
    if ram and DT_INIT in entradas:
        e.append("a versão só na RAM não pode ter DT_INIT")
    if ram and b"/setting" in dados:
        e.append("a versão só na RAM não pode citar /setting, que é permanente")
    if not ram and DT_INIT not in entradas:
        faltam.add(DT_INIT)
    if faltam:
        return e + [f"entradas dinâmicas ausentes: {sorted(faltam)}"]
    init = entrada if ram else entradas[DT_INIT]
    if init & 3:
        e.append("entrada não aponta para código ARM alinhado")
    if not init or not _dentro(cargas, init & ~3, 4, X):
        e.append("entrada fora de memória executável")

    def ler(va: int, tam: int, nome: str) -> bytes:
        for c in cargas:
            if c.va <= va and va + tam <= c.va + c.arq:
                return dados[c.off + va - c.va:c.off + va - c.va + tam]
        raise ValueError(f"{nome} fora de PT_LOAD")

    if entradas[DT_SYMENT] != 16:
        e.append("DT_SYMENT diferente de 16")
    _, n = struct.unpack("<II", ler(entradas[DT_HASH], 8, "DT_HASH"))
    textos = ler(entradas[DT_STRTAB], entradas[DT_STRSZ], "DT_STRTAB")
    if DT_GNU_HASH in entradas:
        ler(entradas[DT_GNU_HASH], 16, "DT_GNU_HASH")
    vistos: set[bytes] = set()
    for i, (nome, _, _, _, _, sec) in enumerate(
            struct.iter_unpack("<IIIBBH", ler(entradas[DT_SYMTAB], n * 16, "DT_SYMTAB"))):
        if not nome:
            continue
        if i and nome >= len(textos):
            raise ValueError("nome de símbolo fora de DT_STRTAB")
        s = textos[nome:textos.index(b"\0", nome)]
        if sec == 0:
            e.append(f"símbolo externo não resolvido: {s.decode(errors='replace')}")
        if s in vistos:
            e.append(f"símbolo repetido: {s.decode(errors='replace')}")
        vistos.add(s)
    return e
