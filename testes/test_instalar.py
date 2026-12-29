import unittest
from unittest import mock

from zvu_check import instalar as i

LIB_BOA = b"\x7fELF biblioteca de teste"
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
        p.start()
        self.addCleanup(p.stop)

    def por(self, cam, **k):
        guardado = {}
        i.instalar(cam, LIB_BOA, guardado.update, **k)
        return guardado

    def total(self):
        cam = ComDefeito(FABRICA)
        self.por(cam, modulos=b"exposicao=1\n")
        return cam.n

    def test_ida_e_volta(self):
        for kemco in (FABRICA[i.KEMCO], b"warm.mode=0\n"):
            cam = i.CameraSimulada(FABRICA | {i.KEMCO: kemco})
            antes = dict(cam.arquivos)
            guardado = self.por(cam, modulos=b"exposicao=1\n")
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

    def test_defeito_em_cada_gravacao_volta_ao_original(self):
        total = self.total()
        self.assertGreaterEqual(total, 6)
        for tipo in TIPOS:
            for q in range(total):
                with self.subTest(tipo=tipo, gravacao=q):
                    cam = ComDefeito(FABRICA, q, tipo)
                    with self.assertRaises(i.Falhou):
                        self.por(cam, modulos=b"exposicao=1\n")
                    self.assertIsNotNone(cam.onde)
                    self.assertEqual(cam.arquivos, FABRICA)

    def test_sem_energia_na_instalacao(self):
        risco = set()
        for tipo in APAGOES:
            for q in range(self.total()):
                cam, guardado = ComDefeito(FABRICA, q, tipo), {}
                with self.assertRaises(Energia):
                    i.instalar(cam, LIB_BOA, guardado.update, b"exposicao=1\n")
                if cam.ligar(LIB_BOA) == "nao liga":
                    risco.add(cam.onde)
                i.desinstalar(cam, guardado)
                self.assertEqual(cam.arquivos, FABRICA)
        # Único ponto sem saída por software: a troca do modo de partida.
        self.assertEqual(risco, {i.DMODE})

    def test_defeito_e_falta_de_energia_na_remocao(self):
        pronta = i.CameraSimulada(FABRICA)
        guardado = self.por(pronta)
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


if __name__ == "__main__":
    unittest.main()
