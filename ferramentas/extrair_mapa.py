"""Gera mapa/projetos.json a partir de clones locais dos projetos originais.

Uso: python ferramentas/extrair_mapa.py PASTA_DOS_CLONES
Só lê texto; não executa nada dos clones. Registra literais citados no código,
portanto endereços calculados durante a execução podem escapar.
"""
import json
import re
import subprocess
import sys
from pathlib import Path

PROJETOS = {
    "Plugin": ("nolan2628_ZVE10-Plugin", ["src", "include", "liro"]),
    "CustomLUT": ("dino2048_ZV-E10-Custom-LUT", ["src"]),
    "Mods": ("dino2048_ZV-E10-Mods", ["src"]),
    "RE-mods": ("qn06142_zv-e10-re", ["mods"]),
}
CHAVES = {0x00A5000B, 0x00A5000C, 0x01071C54}  # chaves de Wi-Fi no Backup
# Coincidências que não são endereços: constantes de cor, máscaras e versões.
IGNORAR = {0x10101, 0x7F7F7F, 0x7A0020, 0xF0002}
CATEGORIAS = ["av_cam", "interface", "chaves_backup", "pastas"]


def git(repo: Path, *args: str) -> str:
    return subprocess.run(["git", "-C", str(repo), *args], capture_output=True,
                          encoding="utf-8", check=True).stdout


def av_cam(v: int) -> int | None:
    if 0x635C6000 <= v < 0x64650000:
        v -= 0x60000000  # endereço virtual para físico
    return v & ~1 if 0x035C6000 <= v < 0x04650000 else None


def extrair(repo: Path, pastas: list[str]) -> dict:
    r = {c: set() for c in CATEGORIAS}
    for nome in git(repo, "ls-files", *pastas).splitlines():
        if not nome.endswith((".c", ".h", ".S")) or re.search(r"font|builtin|/test", nome):
            continue
        texto = (repo / nome).read_text(encoding="utf-8", errors="ignore")
        r["pastas"].update(re.findall(r"/setting/zv[a-z]\b", texto))
        for h in re.findall(r"0x([0-9A-Fa-f]{5,8})u?\b", texto):
            v = int(h, 16)
            a = av_cam(v) if len(h) >= 7 else None
            if v in CHAVES:
                r["chaves_backup"].add(f"0x{v:08X}")
            elif a is not None:
                r["av_cam"].add(f"0x{a:08X}")
            elif 0x10000 <= v < 0x2000000 and v & 0xFFF and v & 0xFFFF != 0xFFFF and v not in IGNORAR:
                r["interface"].add(f"0x{v:08X}")
    return {c: sorted(i) for c, i in r.items()}


def main() -> None:
    base = Path(sys.argv[1])
    projetos = {}
    for nome, (pasta, pastas) in PROJETOS.items():
        repo = base / pasta
        projetos[nome] = {"commit": git(repo, "rev-parse", "HEAD").strip(), **extrair(repo, pastas)}
    # Guarda só o que aparece em mais de um projeto: é o que interessa para conflitos.
    totais = {n: {c: len(p[c]) for c in CATEGORIAS} for n, p in projetos.items()}
    for c in CATEGORIAS:
        vezes: dict[str, int] = {}
        for p in projetos.values():
            for i in p[c]:
                vezes[i] = vezes.get(i, 0) + 1
        for p in projetos.values():
            p[c] = [i for i in p[c] if vezes[i] > 1]
    saida = Path(__file__).resolve().parent.parent / "mapa" / "projetos.json"
    saida.write_text(json.dumps({
        "nota": "Literais citados por mais de um projeto. Indica disputa possível, não falha provada.",
        "categorias": CATEGORIAS, "totais_citados": totais, "projetos": projetos,
    }, ensure_ascii=False, indent=1) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
