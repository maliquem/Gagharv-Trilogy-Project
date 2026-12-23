"""Fotografa a janela do instalador nos estados reais, escondida: python -X utf8 tests/instalador_fotos.py

Grava em work/tmp/instalador/fotos; escreve "corta: ..." se um texto não cabe, "sobrepõe: ..." ou "fora: ...", e "(rola: ...)" quando o texto ganhou barra de rolagem. Precisa de tools/pacote.py já rodado.
"""
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import pacote

OUT = pacote.TMP / "fotos"
LONG = OUT / "Coleção de RPGs japoneses dos anos noventa/英雄伝説 ガガーブトリロジー/The Legend of Heroes"

for where in ("com disco", "instalado"):
    for game in pacote.GAMES.values():
        home = LONG / where / game[2] / "gagharv_patch"
        home.mkdir(parents=True, exist_ok=True)
        (home / "journal.txt").write_text("state\tinstalled\tx\n")
        if where == "com disco":
            big = LONG / where / game[2] / "DISC" / game[3]
            big.parent.mkdir(parents=True, exist_ok=True)
            big.touch()
            subprocess.run(["fsutil", "sparse", "setflag", str(big)], check=True, capture_output=True)        # tem o tamanho, mas não ocupa o disco
            with open(big, "r+b") as f:
                f.truncate((pacote.ROOT / "work/discs" / next(g for g, v in pacote.GAMES.items() if v is game) / game[3]).stat().st_size)
exe = OUT / "fotos.exe"
pacote.compile(exe, "/main:Shots", str(Path(__file__).with_suffix(".cs")))
bad = ""
for name, scale, width in (("100", 1, 0), ("150", 1.5, 0), ("200", 2, 0), ("larga", 1, 1100)):
    r = subprocess.run([str(exe), str(OUT), str(LONG), str(scale), str(width), "0", name], capture_output=True, encoding="utf-8", errors="replace")
    assert r.returncode == 0, r.stderr
    bad += r.stdout
exe.unlink()
shutil.rmtree(OUT / LONG.relative_to(OUT).parts[0])
print(bad + f"fotos em {OUT}")
sys.exit(any(not x.startswith("(rola") for x in bad.splitlines()))
