import hashlib
import io
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from zvu_check.backup import Particao
from zvu_check.bibliotecas import conferir_bibliotecas
from zvu_check.ext2 import Ext2


class Invalidos(unittest.TestCase):
    def test_nao_e_ext2(self):
        for b in (b"", bytes(4096), os.urandom(500)):
            with self.assertRaises(ValueError):
                Ext2(io.BytesIO(b))


@unittest.skipUnless(shutil.which("mke2fs"), "precisa do mke2fs (roda no GitHub Actions)")
class ComImagem(unittest.TestCase):
    INICIO = 1 << 20

    def montar(self, bloco: int):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        t = Path(d.name)
        (t / "usr/lib").mkdir(parents=True)
        (t / "usr/outra").mkdir()
        # Tamanhos que passam pelos blocos diretos, indiretos e duplos, e por buracos.
        self.dados = {"a.so": os.urandom(5000), "b.so": os.urandom(200_000),
                      "c.so": os.urandom(18_000_000 if bloco == 4096 else 20_000_000),
                      "d.so": b"x" + bytes(9_000_000) + b"y", "vazio.so": b""}
        for n, b in self.dados.items():
            (t / "usr/lib" / n).write_bytes(b)
        for i in range(300):
            (t / "usr/lib" / f"arquivo_com_nome_comprido_{i:04}").touch()
        (t / "usr/outra/ausente.so").write_bytes(b"pasta errada")
        subprocess.run(["mke2fs", "-q", "-t", "ext2", "-b", str(bloco), "-d", t / "usr",
                        "-O", "none,filetype,sparse_super", t / "fs", "80M"], check=True, capture_output=True)
        with (t / "nflasha.read1.bin").open("wb") as f:
            f.write(bytes(self.INICIO) + (t / "fs").read_bytes())
        return t

    def test_leitura_e_comparacao(self):
        for bloco in (1024, 4096):
            with self.subTest(bloco=bloco):
                t = self.montar(bloco)
                with (t / "nflasha.read1.bin").open("rb") as f:
                    fs = Ext2(f, self.INICIO)
                    achados = dict(fs.arquivos())
                    self.assertEqual(len(achados), 306)
                    for n, b in self.dados.items():
                        self.assertTrue(fs.conteudo(achados["lib/" + n]) == b, n)
                esperado = {n: hashlib.sha256(b).hexdigest() for n, b in self.dados.items()}
                esperado |= {"b.so": "0" * 64, "ausente.so": "0" * 64}
                r = conferir_bibliotecas(t, Particao("x", self.INICIO, 0, "", False), esperado)
                self.assertEqual(r, {n: "igual" for n in self.dados} |
                                 {"b.so": "diferente", "ausente.so": "ausente"})


if __name__ == "__main__":
    unittest.main()
