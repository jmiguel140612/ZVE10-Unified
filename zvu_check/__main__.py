from __future__ import annotations

import argparse
import json
import sys
from itertools import combinations
from pathlib import Path

from .backup import conferir, ler_particoes
from .bibliotecas import conferir_bibliotecas, conferir_dupla, conferir_video, gerar_impressoes, gerar_impressoes_lib, ler_av_cam, ler_libmpr, regra_dupla
from .elf import checar
from .instalar import Falhou, Recusado, camera_do_backup, ensaiar
from .nucleo import (ManifestoInvalido, comparar, comparar_projetos, ler_mapa,
                     ler_modulos, verificar)


def _mostrar(achados) -> None:
    for a in achados:
        print(f"{'CONFLITO' if a.grave else 'AVISO   '} [{a.regra}] {' x '.join(a.modulos)}: {a.texto}")


def main(argv: list[str] | None = None) -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    p = argparse.ArgumentParser(prog="zvu_check",
                                description="Verificador offline. Não acessa a câmera.")
    s = p.add_subparsers(dest="cmd", required=True)
    s.add_parser("listar", help="lista os módulos")
    v = s.add_parser("verificar", help="verifica uma combinação de módulos")
    v.add_argument("modulos", nargs="+")
    v.add_argument("--firmware", default="2.03")
    s.add_parser("pares", help="mostra conflitos entre todos os pares de módulos")
    s.add_parser("projetos", help="compara os projetos originais entre si")
    b = s.add_parser("binario", help="checa a estrutura do binário do núcleo")
    b.add_argument("arquivo", type=Path)
    b.add_argument("--ram", action="store_true", help="versão posta na câmera já ligada")
    k = s.add_parser("backup", help="confere um backup da câmera já salvo no PC")
    k.add_argument("pasta", type=Path)
    k.add_argument("--outra", type=Path,
                   help="sessão anterior que caiu no meio, usada como segunda leitura da nflasha")
    k.add_argument("--relatorio", action="store_true",
                   help="grava offline-verification.json na pasta, para a restauração")
    lib = s.add_parser("bibliotecas", help="confere no backup se os módulos servem para esta câmera")
    lib.add_argument("pasta", type=Path)
    dup = s.add_parser("dupla", help="confere no backup os pontos que a dupla exposição de 24 MP usa")
    dup.add_argument("pasta", type=Path)
    vid = s.add_parser("video", help="confere no backup as tabelas do vídeo em 4:2:2, HD e 4K")
    vid.add_argument("pasta", type=Path)
    imp = s.add_parser("impressoes", help="gera do backup as somas que o motor de 24 MP confere antes de agir")
    imp.add_argument("pasta", type=Path)
    ens = s.add_parser("ensaiar", help="simula instalar e remover o núcleo com os arquivos de um backup")
    ens.add_argument("pasta", type=Path)
    ens.add_argument("biblioteca", type=Path)
    args = p.parse_args(argv)
    try:
        if args.cmd == "binario":
            problemas = checar(args.arquivo.read_bytes(), ram=args.ram)
            for x in problemas:
                print(f"RECUSADO: {x}")
            if not problemas:
                print("Estrutura aceita. Isso não prova que o binário é seguro na câmera.")
            return 1 if problemas else 0
        if args.cmd == "backup":
            laudo = conferir(args.pasta, outra=args.outra)
            for x in laudo.avisos:
                print(f"AVISO    {x}")
            for x in laudo.problemas:
                print(f"PROBLEMA {x}")
            if not laudo.aprovado:
                print("BACKUP REPROVADO. Não altere a câmera com ele.")
                return 1
            if args.relatorio:
                with (args.pasta / "offline-verification.json").open("x", encoding="utf-8") as f:
                    json.dump(laudo.relatorio, f, indent=2)
            print("Backup íntegro. Isso não prova que a restauração funciona.")
            return 0
        if args.cmd == "bibliotecas":
            r = conferir_bibliotecas(args.pasta)
            for nome, estado in r.items():
                print(f"{estado:<10} {nome}")
            if set(r.values()) != {"igual"}:
                print("REPROVADO. Não ligue os módulos de menu nesta câmera.")
                return 1
            print("As bibliotecas são as esperadas pelos módulos de menu.")
            return 0
        if args.cmd == "dupla":
            sistema = next(p for p in ler_particoes() if p.nome == "nflasha3")
            r = conferir_dupla(args.pasta, sistema, regra_dupla(), ler_libmpr(args.pasta))
            for nome, estado in r.items():
                print(f"{estado:<10} {nome}")
            if set(r.values()) != {"igual"}:
                print("REPROVADO. A dupla exposição de 24 MP não serve para esta câmera.")
                return 1
            print("Os pontos internos são os esperados. Isso não prova que a função é estável.")
            return 0
        if args.cmd == "video":
            if (nucleo := ler_av_cam(args.pasta)) is None:
                raise ValueError("av-cam.bin ausente no backup")
            falhou = False
            for rotulo, nome in (("HD", "tabela_422.h"), ("4K", "tabela_4k422.h")):
                certos, so_ligada, ruins = conferir_video(nucleo, nome)
                print(f"{rotulo}: {certos} iguais, {so_ligada} só com a câmera ligada, {len(ruins)} diferentes "
                      + " ".join(f"{x:#010x}" for x in ruins))
                falhou |= bool(ruins)
            print("REPROVADO. Não ligue os modos com diferença." if falhou else
                  "As tabelas são as esperadas. Isso não prova que o vídeo grava.")
            return int(falhou)
        if args.cmd == "impressoes":
            print("/* ==== nucleo/dupla/impressoes.h ==== */\n" + gerar_impressoes(args.pasta))
            print("/* ==== nucleo/impressoes_lib.h ==== */\n" + gerar_impressoes_lib(args.pasta), end="")
            return 0
        if args.cmd == "ensaiar":
            try:
                ensaiar(camera_do_backup(args.pasta), args.biblioteca.read_bytes())
            except (Recusado, Falhou) as e:
                print(f"REPROVADO: {e}")
                return 1
            print("Ensaio aprovado: instalou, ligou e voltou ao original na simulação.")
            return 0
        if args.cmd == "projetos":
            mapa = ler_mapa()
            for a, b in combinations(mapa["projetos"], 2):
                r = comparar_projetos(mapa, a, b)
                print(f"{a} x {b}: " + ", ".join(f"{k}={len(i)}" for k, i in r.items()))
            return 0
        mods = ler_modulos()
        if args.cmd == "listar":
            for m in mods.values():
                marca = "bloqueado" if m.bloqueado else "experimental" if m.experimental else ""
                print(f"{m.nivel}  {m.id:26} {m.nome}{f' [{marca}]' if marca else ''}")
            return 0
        if args.cmd == "pares":
            for a, b in combinations(mods.values(), 2):
                _mostrar(comparar(a, b))
            return 0
        r = verificar(mods, args.modulos, args.firmware)
        _mostrar(r.achados)
        print("Sem conflito conhecido. Isso não prova que a combinação é segura na câmera."
              if r.aprovado else "REPROVADO")
        return 0 if r.aprovado else 1
    except (ManifestoInvalido, KeyError, OSError, ValueError) as e:
        print(f"Erro: {e.args[0] if isinstance(e, KeyError) else e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
