import hashlib
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

from zvu_check.__main__ import main
from zvu_check.nucleo import (RAIZ, ManifestoInvalido, Trecho, comparar,
                              comparar_projetos, ler_mapa, ler_modulo,
                              ler_modulos, verificar)

BASE = '''id = "x"
nome = "X"
nivel = "B"
experimental = false
firmware = ["2.03"]
origem = "o"
fonte = "f"
'''


def ler_texto(texto: str, nome: str = "x"):
    with tempfile.TemporaryDirectory() as d:
        p = Path(d) / f"{nome}.toml"
        p.write_text(texto, encoding="utf-8")
        return ler_modulo(p)


class Trechos(unittest.TestCase):
    def test_limites(self):
        t = Trecho("av-cam", 100, 4)
        self.assertTrue(t.sobrepoe(Trecho("av-cam", 103, 1)))
        self.assertTrue(t.sobrepoe(Trecho("av-cam", 90, 50)))
        self.assertFalse(t.sobrepoe(Trecho("av-cam", 104, 4)))
        self.assertFalse(t.sobrepoe(Trecho("av-cam", 96, 4)))
        self.assertFalse(t.sobrepoe(Trecho("libObj.so", 100, 4)))


class Manifestos(unittest.TestCase):
    def test_valido(self):
        self.assertEqual(ler_texto(BASE).id, "x")

    def test_invalidos(self):
        a = "[[altera]]\nendereco = 0x03928448\ntamanho = 2\n"
        casos = {
            "campo desconhecido": BASE + 'recurso_exclusivo = ["a"]\n',
            "id diferente": BASE.replace('id = "x"', 'id = "y"'),
            "nível": BASE.replace('"B"', '"Z"'),
            "sem firmware": BASE.replace('["2.03"]', "[]"),
            "falta campo": BASE.replace('origem = "o"\n', ""),
            "texto no lugar de lista": BASE + 'exclui = "abc"\n',
            "fora da faixa": BASE + a.replace("0x03928448", "0x10"),
            "tamanho zero": BASE + a.replace("= 2", "= 0"),
            "original sem novo": BASE + a + 'original = "0720"\n',
            "bytes a menos": BASE + a + 'original = "07"\nnovo = "4420"\n',
            "não hexadecimal": BASE + a + 'original = "zzzz"\nnovo = "4420"\n',
            "repetido": BASE + a + a,
            "TOML quebrado": BASE + "[[altera",
        }
        for nome, texto in casos.items():
            with self.subTest(nome), self.assertRaises(ManifestoInvalido):
                ler_texto(texto)


class ConflitosDaAuditoria(unittest.TestCase):
    """Critério da etapa 0: detectar sozinho os conflitos da seção 6."""

    @classmethod
    def setUpClass(cls):
        cls.mods, cls.mapa = ler_modulos(), ler_mapa()

    def regras(self, a, b, grave=True):
        return {x.regra for x in comparar(self.mods[a], self.mods[b]) if x.grave == grave}

    def test_plugin_x_custom_lut(self):
        r = comparar_projetos(self.mapa, "Plugin", "CustomLUT")
        self.assertEqual(len(r["av_cam"]), 41)
        self.assertGreaterEqual(len(r["interface"]), 26)
        self.assertEqual(r["pastas"], ["/setting/zvc"])
        self.assertIn("dono", self.regras("cor.lut_nolan", "cor.lut_dino"))

    def test_plugin_x_mods(self):
        r = comparar_projetos(self.mapa, "Plugin", "Mods")
        self.assertEqual(r["interface"], ["0x00D778E4"])
        self.assertEqual(len(r["chaves_backup"]), 3)
        self.assertIn("bytes", self.regras("wifi.5g_nolan", "wifi.5g_dino"))

    def test_plugin_x_isominss(self):
        self.assertIn("0x03BD3FDC", comparar_projetos(self.mapa, "Plugin", "RE-mods")["av_cam"])
        self.assertIn("dono", self.regras("exposicao.vel_min_nolan", "exposicao.vel_min_re"))

    def test_hires_x_bitrate(self):
        self.assertIn("bytes", self.regras("video.hires49k", "video.bitrate_boost"))

    def test_hires_x_opengate_so_aviso_de_linhas(self):
        self.assertEqual(self.regras("video.hires49k", "video.opengate32"), set())
        self.assertEqual(self.regras("video.hires49k", "video.opengate32", False), {"compartilhado"})

    def test_custom_lut_x_mods_so_interface(self):
        r = comparar_projetos(self.mapa, "CustomLUT", "Mods")
        self.assertEqual(r["av_cam"], [])
        self.assertEqual(r["interface"], ["0x00B8E0CB", "0x00FAB968"])

    def test_quantidade_de_trechos(self):
        self.assertEqual(len(self.mods["video.hires49k"].trechos), 33)
        self.assertEqual(len(self.mods["video.opengate32"].trechos), 26)


class Selecao(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mods = ler_modulos()

    def regras(self, *ids, fw="2.03"):
        return {a.regra for a in verificar(self.mods, list(ids), fw).achados if a.grave}

    def test_regras(self):
        self.assertEqual(self.regras("exposicao.menus_dino", "cor.lut_dino"), set())
        self.assertEqual(self.regras("video.hires49k", "video.opengate32"), {"experimental"})
        self.assertIn("bloqueado", self.regras("foto.raw14"))
        self.assertIn("exclui", self.regras("foto.raw14", "video.opengate32"))
        self.assertEqual(self.regras("cor.lut_dino", fw="9.99"), {"firmware"})

    def test_ordem_e_repeticao_nao_mudam_resultado(self):
        self.assertEqual(self.regras("wifi.5g_dino", "wifi.5g_nolan"),
                         self.regras("wifi.5g_nolan", "wifi.5g_dino"))
        self.assertEqual(self.regras("cor.lut_dino", "cor.lut_dino"), set())

    def test_codigos_de_saida(self):
        self.assertEqual(main(["verificar", "cor.lut_dino"]), 0)
        self.assertEqual(main(["verificar", "foto.raw14"]), 1)
        self.assertEqual(main(["verificar", "nao.existe"]), 2)


class CodigoDeTerceiros(unittest.TestCase):
    def test_copia_sem_alteracoes(self):
        somas = list((RAIZ / "terceiros").glob("*/SHA256SUMS"))
        self.assertTrue(somas)
        for s in somas:
            for linha in s.read_text(encoding="utf-8").splitlines():
                soma, nome = linha.split()
                dados = (s.parent / nome.lstrip("*")).read_bytes()
                self.assertEqual(hashlib.sha256(dados).hexdigest(), soma, nome)


class RepositorioLimpo(unittest.TestCase):
    """Barra segredos, backups da câmera e binários versionados por engano."""

    PROIBIDOS = re.compile(
        r"(^|/)\.env(\.|$)|(^|/)id_(rsa|ed25519)|"
        r"\.(pem|key|p12|pfx|img|bin|dat|so|ko|elf|exe|zip|7z|arw|jpe?g|mp4|dng)$", re.I)
    SEGREDOS = re.compile(
        r"gh[pousr]_[A-Za-z0-9]{30,}|github_pat_\w{30,}|sk-[A-Za-z0-9_-]{24,}|AKIA[0-9A-Z]{16}|"
        r"-----BEGIN [A-Z ]*PRIVATE KEY|[A-Za-z]:[\\/]Users[\\/]\w+|"
        r"[\w.+-]+@(gmail|hotmail|outlook|yahoo|icloud)\.")

    def test_arquivos_versionados(self):
        nomes = subprocess.run(["git", "-C", str(RAIZ), "ls-files", "-z"], check=True,
                               capture_output=True, encoding="utf-8").stdout.split("\0")
        nomes = [n for n in nomes if n]
        self.assertTrue(nomes)
        for n in nomes:
            with self.subTest(n):
                self.assertIsNone(self.PROIBIDOS.search(n))
                self.assertIsNone(self.SEGREDOS.search((RAIZ / n).read_text(encoding="utf-8")))


class TabelasDeVideo(unittest.TestCase):
    NOMES = {"tabela_422.h": (33, 6), "tabela_4k422.h": (9, 0)}

    def test_conferencia(self):
        from zvu_check.bibliotecas import AV_CAM_PA, conferir_video, ler_tabela_video, regra_dupla
        for nome, (total, so_ligada) in self.NOMES.items():
            pontos = ler_tabela_video(nome)
            self.assertEqual(len(pontos), total)
            nucleo = bytearray(regra_dupla()["tamanho"])
            for pa, antes, _ in pontos:
                i = pa - AV_CAM_PA
                if i < len(nucleo):
                    nucleo[i:i + len(antes)] = antes
            self.assertEqual(conferir_video(nucleo, nome), (total - so_ligada, so_ligada, []))
            nucleo[pontos[4][0] - AV_CAM_PA] ^= 1
            self.assertEqual(conferir_video(nucleo, nome)[2], [pontos[4][0]])

    def test_4k_coerente_com_hd_e_travado(self):
        from zvu_check.bibliotecas import ler_tabela_video
        hd = {pa: antes for pa, antes, _ in ler_tabela_video("tabela_422.h")}
        k4 = {pa: antes for pa, antes, _ in ler_tabela_video("tabela_4k422.h")}
        comuns = hd.keys() & k4.keys()
        self.assertEqual(len(comuns), 6)
        self.assertTrue(all(hd[p] == k4[p] for p in comuns))
        self.assertIn("#define ZVU_4K_CONFERIDO 0\n", (RAIZ / "nucleo/tabela_4k422.h").read_text(encoding="utf-8"))


class MapaDupla(unittest.TestCase):
    def test_pontos_dentro_do_arquivo(self):
        from zvu_check.bibliotecas import regra_dupla
        r = regra_dupla()
        self.assertEqual(len(set(r["funcoes"])), 25)
        for f in r["funcoes"]:
            self.assertTrue(r["base"] <= f < r["base"] + r["tamanho"], hex(f))
        self.assertEqual([len(t["bytes"]) for t in r["libmpr.so"]], [16, 104])

    def test_enderecos_iguais_no_motor(self):
        import re
        from zvu_check.bibliotecas import regra_dupla
        c = (RAIZ / "nucleo/dupla/plataforma.h").read_text(encoding="utf-8")
        no_motor = sorted(int(x, 16) for x in re.findall(r"END_\w+ = (0x\w+)", c))
        self.assertEqual(no_motor, sorted(regra_dupla()["funcoes"]))

    def test_pontos_do_botao_batem_com_o_codigo(self):
        from zvu_check.bibliotecas import regra_botao
        c = (RAIZ / "nucleo/mod_dupla.c").read_text(encoding="utf-8")
        r = regra_botao()
        # A última não tem endereço fixo: as funções são achadas pelo nome.
        self.assertEqual([*r, "libosal_uipc.so"], re.findall(r'"/usr/lib/([^"]+)"', c))
        for f in Path("nucleo").glob("*.c"):
            self.assertNotRegex(f.read_text(encoding="utf-8"), r"zvu_fn\(ZVU_L_OSAL|base\[L_OSAL")
        for nome, prefixo in (("libObj.so", "OBJ"), ("viewUnified2.so", "VIEW"), ("libmpr.so", "MPR")):
            no_codigo = [int(x, 16) for x in re.findall(prefixo + r"_\w+ = (0x\w+)", c)]
            if prefixo == "VIEW":
                lista = c.split("telas[] = {")[1].split("}")[0]
                no_codigo += [int(x, 16) for x in re.findall(r"0x\w+", lista)]
            self.assertEqual(no_codigo, r[nome])

    def test_impressoes_das_bibliotecas(self):
        import zlib
        from zvu_check.bibliotecas import texto_impressoes_lib
        dados = bytes(range(64))
        t = texto_impressoes_lib({"a": dados, "b": dados}, {"a": [0], "b": [0x11]})
        self.assertIn(f"{{ 1u, 0x00000011u, {zlib.crc32(dados[16:32]):#010x}u }}", t)
        for ruim in ({"c": [0]}, {"a": [0x33]}):
            with self.assertRaises(ValueError):
                texto_impressoes_lib({"a": dados}, ruim)

    def test_impressoes(self):
        import zlib
        from zvu_check.bibliotecas import texto_impressoes
        dados = bytes(range(256))
        t = texto_impressoes(dados, 0x1000, [0x1010, 0x10e0])
        self.assertIn(f"0x00001010u, {zlib.crc32(dados[16:48]):#010x}u", t)
        self.assertIn("N_IMPRESSOES 2u", t)
        for ruim in (0x0FFF, 0x10E1):
            with self.assertRaises(ValueError):
                texto_impressoes(dados, 0x1000, [ruim])


if __name__ == "__main__":
    unittest.main()
