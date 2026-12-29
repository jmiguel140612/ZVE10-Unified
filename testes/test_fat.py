import hashlib
import io
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from zvu_check.backup import Particao
from zvu_check.bibliotecas import conferir_dupla
from zvu_check.fat import ler_arquivo


def fat16(dados: bytes) -> bytearray:
    """Imagem FAT16 mínima com um arquivo em ordem inversa de grupos."""
    setores, por_fat = 5000, 20
    s = bytearray(setores * 512)
    struct.pack_into("<HBHBHHBH", s, 11, 512, 1, 1, 1, 16, setores, 0xF8, por_fat)
    s[510:512] = b"\x55\xaa"
    grupos = list(range(1 + -(-len(dados) // 512), 1, -1))
    for g, prox in zip(grupos, grupos[1:] + [0xFFFF]):
        struct.pack_into("<H", s, 512 + 2 * g, prox)
    raiz = (1 + por_fat) * 512
    s[raiz:raiz + 11], s[raiz + 11] = b"SISTEMA    ", 0x08
    e = raiz + 32
    s[e:e + 11] = b"AV-CAM  BIN"
    struct.pack_into("<HI", s, e + 26, grupos[0], len(dados))
    for i, g in enumerate(grupos):
        b = dados[i * 512:i * 512 + 512]
        ini = raiz + 512 + (g - 2) * 512
        s[ini:ini + len(b)] = b
    return s


class Fat(unittest.TestCase):
    def test_leitura(self):
        dados = os.urandom(5000)
        f = io.BytesIO(bytes(4096) + fat16(dados))
        self.assertEqual(ler_arquivo(f, 4096, "av-cam.bin"), dados)
        self.assertIsNone(ler_arquivo(f, 4096, "outro.bin"))
        self.assertIsNone(ler_arquivo(f, 4096, "sistema"))

    def test_invalidos(self):
        for b in (b"", bytes(4096), os.urandom(300)):
            with self.assertRaises(ValueError):
                ler_arquivo(io.BytesIO(b), 0, "a.bin")
        s = fat16(os.urandom(5000))
        with self.assertRaises(ValueError):
            ler_arquivo(io.BytesIO(s[:12000]), 0, "av-cam.bin")
        for i in range(2, 13):  # todos os grupos apontam para fora do disco
            struct.pack_into("<H", s, 512 + 2 * i, 60000)
        with self.assertRaises(ValueError):
            ler_arquivo(io.BytesIO(s), 0, "av-cam.bin")

    @unittest.skipUnless(shutil.which("mkfs.fat") and shutil.which("mcopy"),
                         "precisa de dosfstools e mtools (roda no GitHub Actions)")
    def test_imagens_reais(self):
        dados = os.urandom(3_000_001)
        for bits, grupo, mib in ((12, 32, 48), (16, 4, 48), (32, 1, 48)):
            with self.subTest(bits=bits), tempfile.TemporaryDirectory() as d:
                t = Path(d)
                (t / "av-cam.bin").write_bytes(dados)
                (t / "nome comprido de outro arquivo.txt").write_bytes(b"x" * 9000)
                (t / "img").write_bytes(bytes(mib << 20))
                subprocess.run(["mkfs.fat", "-F", str(bits), "-s", str(grupo), t / "img"],
                               check=True, capture_output=True)
                subprocess.run(["mmd", "-i", t / "img", "::mode"], check=True, capture_output=True)
                (t / "dmode").write_bytes(b"3\n")
                subprocess.run(["mcopy", "-i", t / "img", t / "dmode", "::mode/dmode"], check=True)
                for n in ("nome comprido de outro arquivo.txt", "av-cam.bin"):
                    subprocess.run(["mcopy", "-i", t / "img", t / n, "::"], check=True, capture_output=True)
                with (t / "img").open("rb") as f:
                    self.assertTrue(ler_arquivo(f, 0, "av-cam.bin") == dados)
                    self.assertEqual(ler_arquivo(f, 0, "mode/dmode"), b"3\n")
                    self.assertIsNone(ler_arquivo(f, 0, "mode/preload"))
                    self.assertIsNone(ler_arquivo(f, 0, "nada/dmode"))
                    self.assertIsNone(ler_arquivo(f, 0, "mode"))


class Dupla(unittest.TestCase):
    def conferir(self, lib, dados=b"nucleo"):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "nflasha.read1.bin").write_bytes(fat16(dados))
            regra = {"av_cam_sha256": hashlib.sha256(b"nucleo").hexdigest(),
                     "libmpr.so": [{"posicao": 4, "bytes": "b0b5"}, {"posicao": 8, "bytes": "0000"}]}
            return conferir_dupla(Path(d), Particao("x", 0, 0, "", False), regra, lib)

    def test_resultados(self):
        boa = b"1234\xb0\xb5zz\0\0"
        self.assertEqual(self.conferir(boa), {"av-cam.bin": "igual", "libmpr.so": "igual"})
        self.assertEqual(self.conferir(boa, b"outro")["av-cam.bin"], "diferente")
        self.assertEqual(self.conferir(boa[:9])["libmpr.so"], "diferente")
        self.assertEqual(self.conferir(b"1234\xb0\xb6zz\0\0")["libmpr.so"], "diferente")
        self.assertEqual(self.conferir(None)["libmpr.so"], "ausente")


if __name__ == "__main__":
    unittest.main()
