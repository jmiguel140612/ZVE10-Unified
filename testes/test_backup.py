import hashlib
import json
import tempfile
import unittest
from pathlib import Path

from zvu_check.backup import AREAS, Particao, conferir, ler_particoes

PS = [Particao("nflasha2", 4096, 8192, "/setting", True),
      Particao("nflasha5", 12288, 4096, "WBI", False),
      Particao("nflasha7", 20480, 8192, "raiz", False)]
TOTAL = 32768


class Backup(unittest.TestCase):
    def setUp(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.pasta = Path(d.name)
        self.dados = {a: bytearray(hashlib.sha256(a.encode()).digest() * (TOTAL // 32)) for a in AREAS}
        for a in AREAS:
            for n in (1, 2):
                (self.pasta / f"{a}.read{n}.bin").write_bytes(self.dados[a])
        (self.pasta / "manifest.json").write_text('{"completed": true}', encoding="utf-8")
        self.somar()

    def somar(self):
        (self.pasta / "SHA256SUMS").write_text("".join(
            f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n"
            for p in sorted(self.pasta.glob("*.bin"))), encoding="utf-8")

    def mudar(self, nome, pos, valor, somar=True):
        p = self.pasta / nome
        b = bytearray(p.read_bytes())
        b[pos:pos + len(valor)] = valor
        p.write_bytes(b)
        if somar:
            self.somar()

    def laudo(self):
        return conferir(self.pasta, PS)

    def exige(self, texto):
        l = self.laudo()
        self.assertFalse(l.aprovado)
        self.assertTrue(any(texto in x for x in l.problemas), l.problemas)

    def test_bom(self):
        l = self.laudo()
        self.assertEqual((l.problemas, l.avisos), ([], []))
        r = l.relatorio["partitions"][2]
        self.assertEqual((r["name"], r["offset"], r["bytes"]), ("nflasha7", 20480, 8192))
        self.assertEqual(r["read1_sha256"],
                         hashlib.sha256(self.dados["nflasha"][20480:28672]).hexdigest())
        json.dumps(l.relatorio)

    def test_setting_pode_mudar(self):
        self.mudar("nflasha.read2.bin", 5000, b"\0\1\2")
        l = self.laudo()
        self.assertTrue(l.aprovado)
        self.assertIn("nflasha2", l.avisos[0])
        self.assertIn("em 1 blocos de 4 KiB: 0x0", l.avisos[0])
        self.assertFalse(l.relatorio["partitions"][0]["identical"])

    def test_diferencas_graves(self):
        for nome, pos, texto in (("nflasha.read2.bin", 21000, "nflasha7"),
                                 ("nflasha.read2.bin", 28671, "nflasha7"),
                                 ("nflasha.read2.bin", 10, "antes de nflasha2"),
                                 ("nflasha.read2.bin", 17000, "antes de nflasha7"),
                                 ("nflasha.read2.bin", 32767, "depois da última"),
                                 ("nflashaB0.read1.bin", 1, "nflashaB0")):
            with self.subTest(pos=pos, nome=nome):
                antes = (self.pasta / nome).read_bytes()
                self.mudar(nome, pos, bytes([antes[pos] ^ 1]))
                self.exige(texto)
                self.mudar(nome, 0, antes)

    def test_corrompido_no_disco(self):
        for n in (1, 2):
            self.mudar(f"nflasha.read{n}.bin", 21000, b"xyz", somar=False)
        self.exige("corrompido")

    def test_vazia_nas_duas(self):
        for n in (1, 2):
            self.mudar(f"nflasha.read{n}.bin", 20480, bytes(8192))
        self.exige("vazia")

    def test_wbi_zerada_avisa(self):
        for n in (1, 2):
            self.mudar(f"nflasha.read{n}.bin", 12288, bytes(512))
        l = self.laudo()
        self.assertTrue(l.aprovado)
        self.assertIn("WBI", l.avisos[0])

    def test_incompletos(self):
        (self.pasta / "manifest.json").write_text('{"completed": false}', encoding="utf-8")
        self.exige("completo")
        (self.pasta / "manifest.json").unlink()
        self.exige("ausente")
        for n in (1, 2):
            p = self.pasta / f"nflasha.read{n}.bin"
            p.write_bytes(p.read_bytes()[:24576])
        self.somar()
        self.exige("vão até")
        (self.pasta / "nflashaB1.read2.bin").unlink()
        self.exige("faltam arquivos")

    def test_duas_sessoes(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        outra = Path(d.name)
        for a in AREAS:
            (self.pasta / f"{a}.read2.bin").unlink()
        self.somar()

        def preparar(completa=True, pos=None):
            b = bytearray(self.dados["nflasha"])
            if pos is not None:
                b[pos] ^= 1
            (outra / "nflasha.read1.bin").write_bytes(b)
            (outra / "manifest.json").write_text(json.dumps({"completed": False, "reads": [
                {"file": "nflasha.read1.bin", "complete": completa,
                 "sha256": hashlib.sha256(b).hexdigest()}]}), encoding="utf-8")
            return conferir(self.pasta, PS, outra)

        l = preparar()
        self.assertEqual((l.problemas, len(l.avisos)), ([], 1))
        self.assertTrue(preparar(pos=5000).aprovado)      # /setting
        self.assertFalse(preparar(pos=21000).aprovado)    # raiz
        self.assertFalse(preparar(completa=False).aprovado)
        preparar()
        (outra / "nflasha.read1.bin").write_bytes(bytes(TOTAL))
        self.assertTrue(any("corrompido" in x for x in conferir(self.pasta, PS, outra).problemas))
        self.assertFalse(conferir(self.pasta, PS, self.pasta).aprovado)
        self.assertFalse(conferir(self.pasta, PS).aprovado)

    def test_mapa_real(self):
        ps = ler_particoes()
        self.assertEqual(len(ps), 16)
        self.assertEqual({p.nome for p in ps if p.muda}, {"nflasha2", "nflasha4", "nflasha6", "nflasha10", "nflasha11"})
        self.assertEqual(ps[-1].inicio + ps[-1].tamanho, 0x54800000 + 0)


if __name__ == "__main__":
    unittest.main()
