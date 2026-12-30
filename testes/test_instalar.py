import re
import unittest
import zlib
from pathlib import Path
from unittest import mock

from zvu_check import instalar as i

LIB_BOA = b"\x7fELF biblioteca de teste"
MOTOR = b"motor" + b"ZVU1" + zlib.crc32(b"motor").to_bytes(4, "little")
MISTURA = b"mistura"
FABRICA = {
    "/version.txt": i.FIRMWARE + b"\n", i.DMODE: b"3\n",
    i.KEMCO: b"kernel.log=0\r\nwarm.mode=2\r\nwarm.ignore_drop=1\r\n",
}


class Energia(BaseException):
    """A câmera apagou: nem a volta automática roda."""


class ComDefeito(i.CameraSimulada):
    """Falha uma vez, na gravação de número `quando`."""

    def __init__(self, arquivos, quando=None, tipo=None):
        super().__init__(arquivos)
        self.quando, self.tipo, self.n, self.onde = quando, tipo, 0, None

    def _efeito(self, nome, caminho, aplicar, parcial):
        n, self.n = self.n, self.n + 1
        if n != self.quando:
            return aplicar()
        self.onde = nome
        if self.tipo.endswith("parcial"):
            parcial()
        elif self.tipo.endswith("completo") or self.tipo == "corrompe":
            aplicar()
        if self.tipo == "corrompe":
            b = self.arquivos.get(caminho) or b"?"
            self.arquivos[caminho] = bytes([b[0] ^ 1]) + b[1:]
            return
        raise Energia() if self.tipo.startswith("apaga") else OSError("defeito")

    def gravar(self, caminho, dados):
        self._efeito(caminho, caminho, lambda: i.CameraSimulada.gravar(self, caminho, dados),
                     lambda: self.arquivos.__setitem__(caminho, dados[:len(dados) // 2]))

    def trocar_byte(self, caminho, posicao, valor):
        # Um byte dentro de um setor: ou foi trocado ou não.
        self._efeito(caminho, caminho,
                     lambda: i.CameraSimulada.trocar_byte(self, caminho, posicao, valor), lambda: None)

    def apagar(self, caminho):
        self._efeito(caminho, caminho, lambda: i.CameraSimulada.apagar(self, caminho), lambda: None)


TIPOS = ("erro", "erro parcial", "erro completo", "corrompe")
APAGOES = ("apaga", "apaga parcial", "apaga completo")


class Instalar(unittest.TestCase):
    def setUp(self):
        p = mock.patch.object(i, "checar", lambda b: [] if b == LIB_BOA else ["ruim"])
        for m in (p, mock.patch.multiple(i, MISTURA_TAM=len(MISTURA), MISTURA_CRC=zlib.crc32(MISTURA))):
            m.start()
            self.addCleanup(m.stop)

    def por(self, cam, **k):
        guardado = {}
        i.instalar(cam, LIB_BOA, guardado.update, **k)
        return guardado

    def total(self):
        cam = ComDefeito(FABRICA)
        self.por(cam, modulos=b"exposicao=1\n", dupla=(MOTOR, MISTURA))
        return cam.n

    def test_ida_e_volta(self):
        for kemco in (FABRICA[i.KEMCO], b"warm.mode=0\n"):
            cam = i.CameraSimulada(FABRICA | {i.KEMCO: kemco})
            antes = dict(cam.arquivos)
            guardado = self.por(cam, modulos=b"exposicao=1\n", dupla=(MOTOR, MISTURA))
            self.assertEqual(cam.ligar(LIB_BOA), "nucleo")
            self.assertEqual(sum(a != b for a, b in zip(kemco, cam.ler(i.KEMCO))), b"=2" in kemco)
            i.desinstalar(cam, guardado)
            self.assertEqual(cam.arquivos, antes)
            i.desinstalar(cam, guardado)  # repetir não muda nada
            self.assertEqual(cam.arquivos, antes)
        i.ensaiar(i.CameraSimulada(FABRICA), LIB_BOA)

    def test_recusa_sem_tocar(self):
        casos = {
            "firmware": {"/version.txt": b"30110_05.2025031501\n"},
            "sem versão": {"/version.txt": b""},
            "dmode sem quebra de linha": {i.DMODE: b"3"},
            "dmode já alterado": {i.DMODE: b"3p\n"},
            "preload em uso": {i.PRELOAD: b"/log/x.so"},
            "kemco sem linha": {i.KEMCO: b"kernel.log=0\n"},
            "kemco repetido": {i.KEMCO: b"warm.mode=2\nwarm.mode=0\n"},
            "kemco desconhecido": {i.KEMCO: b"warm.mode=1\n"},
            "outro projeto": {"/etc/ld.so.preload": b"/x.so"},
            "restos": {i.ESTADO: b"3A\n"},
        }
        for nome, muda in casos.items():
            with self.subTest(nome):
                cam = i.CameraSimulada(FABRICA | muda)
                with self.assertRaises(i.Recusado):
                    self.por(cam)
                self.assertEqual(cam.arquivos, FABRICA | muda)
        cam = i.CameraSimulada(FABRICA)
        with self.assertRaises(i.Recusado):
            i.instalar(cam, b"outra", dict().update)
        with self.assertRaises(i.Recusado):
            i.instalar(cam, LIB_BOA, mock.Mock(side_effect=OSError("disco cheio")))
        self.assertEqual(cam.arquivos, FABRICA)

    def test_dupla_alterada_recusa_sem_tocar(self):
        for dupla in ((MOTOR[:-1], MISTURA), (b"x" + MOTOR[1:], MISTURA), (b"", MISTURA),
                      (MOTOR, MISTURA[:-1]), (MOTOR, b"Mistura")):
            cam = i.CameraSimulada(FABRICA)
            with self.subTest(dupla=dupla), self.assertRaises(i.Recusado):
                self.por(cam, dupla=dupla)
            self.assertEqual(cam.arquivos, FABRICA)

    def test_defeito_em_cada_gravacao_volta_ao_original(self):
        total = self.total()
        self.assertGreaterEqual(total, 6)
        for tipo in TIPOS:
            for q in range(total):
                with self.subTest(tipo=tipo, gravacao=q):
                    cam = ComDefeito(FABRICA, q, tipo)
                    with self.assertRaises(i.Falhou):
                        self.por(cam, modulos=b"exposicao=1\n", dupla=(MOTOR, MISTURA))
                    self.assertIsNotNone(cam.onde)
                    self.assertEqual(cam.arquivos, FABRICA)

    def test_sem_energia_na_instalacao(self):
        risco = set()
        for tipo in APAGOES:
            for q in range(self.total()):
                cam, guardado = ComDefeito(FABRICA, q, tipo), {}
                with self.assertRaises(Energia):
                    i.instalar(cam, LIB_BOA, guardado.update, b"exposicao=1\n", (MOTOR, MISTURA))
                if cam.ligar(LIB_BOA) == "nao liga":
                    risco.add(cam.onde)
                i.desinstalar(cam, guardado)
                self.assertEqual(cam.arquivos, FABRICA)
        # Único ponto sem saída por software: a troca do modo de partida.
        self.assertEqual(risco, {i.DMODE})

    def test_defeito_e_falta_de_energia_na_remocao(self):
        pronta = i.CameraSimulada(FABRICA)
        guardado = self.por(pronta, dupla=(MOTOR, MISTURA))
        cam = ComDefeito(pronta.arquivos)
        i.desinstalar(cam, guardado)
        risco = set()
        for tipo in TIPOS + APAGOES:
            for q in range(cam.n):
                c = ComDefeito(pronta.arquivos, q, tipo)
                try:
                    i.desinstalar(c, guardado)
                except (Energia, OSError):
                    if c.ligar(LIB_BOA) == "nao liga":
                        risco.add((tipo.startswith("apaga"), c.onde))
                    i.desinstalar(c, guardado)
                self.assertEqual(c.arquivos, FABRICA)
        self.assertEqual(risco, {(True, i.DMODE), (True, i.KEMCO)})

    def test_defeito_permanente_avisa_para_nao_desligar(self):
        class Travada(i.CameraSimulada):
            def gravar(self, caminho, dados):
                if caminho == i.DMODE and dados == b"3\n":
                    raise OSError("sem resposta")
                super().gravar(caminho, dados)
        cam = Travada(FABRICA)
        guardado = self.por(cam)
        with self.assertRaises(i.NaoDesligue):
            i.desinstalar(cam, guardado)


class Constantes(unittest.TestCase):
    def test_iguais_as_do_motor(self):
        h = (Path(__file__).parents[1] / "nucleo/dupla/plataforma.h").read_text(encoding="utf-8")
        tam = int(re.search(r"SA_PROGRAMA_LEN (\d+)u", h)[1])
        crc = int(re.search(r"SA_PROGRAMA_CRC (0x[0-9a-f]+)u", h)[1], 16)
        self.assertEqual((i.MISTURA_TAM, i.MISTURA_CRC), (tam, crc))

    def test_ajustes_iniciais_no_formato_do_nucleo(self):
        c = (Path(__file__).parents[1] / "nucleo/mod_ajustes.c").read_text(encoding="utf-8")
        h = (Path(__file__).parents[1] / "nucleo/nucleo.h").read_text(encoding="utf-8")
        pasta = re.search(r'#else\n#define ZVU_PASTA "(.+)"', h)[1]
        nome = re.search(r'ARQ_AJUSTES ZVU_PASTA "(.+)"', c)[1]
        self.assertEqual(i.AJUSTES, pasta + nome)
        maximo = re.search(r'maximo\[N \+ 1\] = "(\d+)"', c)[1].encode()
        self.assertEqual(len(i.AJUSTES_INICIAIS), len(maximo) + 1)
        self.assertTrue(all(48 <= a <= b for a, b in zip(i.AJUSTES_INICIAIS, maximo)))


if __name__ == "__main__":
    unittest.main()
