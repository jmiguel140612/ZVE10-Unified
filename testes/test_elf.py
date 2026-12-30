import struct
import unittest

from zvu_check.elf import checar

TEXTO, DADOS = 0x100, 0x1200  # DADOS fica no arquivo em 0x200


def montar(*, eflags=0x05000200, extra_seg=(), extra_din=(), tirar=(), init=TEXTO,
           simbolos=((1, 1),), flags_texto=5, flags_pilha=6, dados_va=DADOS, alinha=0x1000,
           tipo=3, entrada=0) -> bytes:
    """ELF mínimo válido, com pontos para introduzir um defeito por vez."""
    textos = b"\0zvu_inicio\0dlsym\0"
    tab = bytes(16) + b"".join(struct.pack("<IIIBBH", n, TEXTO, 4, 0x12, 0, s) for n, s in simbolos)
    sim_off, txt_off, hash_off = 0x110, 0x190, 0x1C0
    din = [(4, hash_off), (5, txt_off), (6, sim_off), (10, len(textos)), (11, 16), (12, init)]
    din = [x for x in din if x[0] not in tirar] + list(extra_din) + [(0, 0)]
    dyn = b"".join(struct.pack("<II", *x) for x in din)
    segs = [(1, 0, 0, 0, 0x1F0, 0x1F0, flags_texto, alinha),
            (1, 0x200, dados_va, dados_va, len(dyn), len(dyn) + 64, 6, alinha),
            (2, 0x200, dados_va, dados_va, len(dyn), len(dyn), 6, 4),
            (0x6474E551, 0, 0, 0, 0, 0, flags_pilha, 16), *extra_seg]
    b = bytearray(0x200 + len(dyn))
    b[:16] = b"\x7fELF\x01\x01\x01" + bytes(9)
    struct.pack_into("<HHIIIIIHHHHHH", b, 16, tipo, 40, 1, entrada, 52, 0, eflags, 52, 32, len(segs), 0, 0, 0)
    for i, s in enumerate(segs):
        struct.pack_into("<8I", b, 52 + 32 * i, *s)
    b[sim_off:sim_off + len(tab)] = tab
    b[txt_off:txt_off + len(textos)] = textos
    struct.pack_into("<II", b, hash_off, 1, len(tab) // 16)
    b[0x200:] = dyn
    return bytes(b)


class Elf(unittest.TestCase):
    def test_minimo_aceito(self):
        self.assertEqual(checar(montar()), [])

    def test_so_na_ram(self):
        self.assertEqual(checar(montar(tirar=(12,), entrada=TEXTO), ram=True), [])
        for ruim in (montar(entrada=TEXTO), montar(tirar=(12,)), montar(tirar=(12,), entrada=DADOS),
                     montar(tirar=(12,), entrada=TEXTO) + b"/setting/zvu"):
            self.assertTrue(checar(ruim, ram=True))

    def test_defeitos(self):
        casos = {
            # Os três do caso #59.
            "PT_TLS": montar(extra_seg=[(7, 0x200, 0x800, 0x800, 0, 0, 4, 4)]),
            "BIND_NOW": montar(extra_din=[(30, 8)]),
            "símbolo repetido": montar(simbolos=((12, 0), (12, 0))),
            # Outros.
            "DT_FLAGS_1": montar(extra_din=[(0x6FFFFFFB, 1)]),
            "PT_GNU_RELRO": montar(extra_seg=[(0x6474E552, 0x200, DADOS, DADOS, 8, 8, 4, 1)]),
            "DT_NEEDED": montar(extra_din=[(1, 1)]),
            "DT_REL": montar(extra_din=[(17, 0x100)]),
            "DT_TEXTREL": montar(extra_din=[(22, 0)]),
            "DT_INIT_ARRAY": montar(extra_din=[(25, DADOS)]),
            "externo": montar(simbolos=((12, 0),)),
            "hard-float": montar(eflags=0x05000400),
            "EABI5": montar(eflags=0x04000200),
            "gravável e executável": montar(flags_texto=7),
            "PT_GNU_STACK": montar(flags_pilha=7),
            "entrada fora": montar(init=DADOS),
            "ARM alinhado": montar(init=TEXTO + 1),
            "ausentes": montar(tirar=(12,)),
            "divide página": montar(dados_va=0x200),
            "alinhamento": montar(dados_va=DADOS + 4),
            "biblioteca compartilhada": montar(tipo=2),
            "acima do limite": montar() + bytes(65536),
        }
        for esperado, dados in casos.items():
            with self.subTest(esperado):
                self.assertTrue(any(esperado in p for p in checar(dados)), checar(dados))

    def test_corrompido_nunca_quebra_nem_passa_truncado(self):
        bom = montar()
        for n in range(len(bom)):
            self.assertTrue(checar(bom[:n]), n)
        for i in range(len(bom)):
            for v in (0x00, 0xFF):
                checar(bom[:i] + bytes([v]) + bom[i + 1:])


if __name__ == "__main__":
    unittest.main()
