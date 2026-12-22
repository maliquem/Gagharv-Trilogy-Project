"""Monta work/game/<jogo> como o instalador da Falcom deixaria, a partir de work/discs. Uso: python -I tools/install.py ed3|ed4|ed5"""
import shutil
import sys
from pathlib import Path

WORK = Path(__file__).resolve().parent.parent / "work"
# o último arquivo é o dado de conferência do disco: o instalador não copia
GAMES = {"ed3": ("ED3_XP", "ED3_DT22.DAT"), "ed4": ("ED4_XP", "PICTURE.DAT"), "ed5": ("ED5_XP", "ED5_DT11.DAT")}

slug = sys.argv[1]
folder, disc_only = GAMES[slug]
src, dst = WORK / "discs" / slug, WORK / "game" / slug
if dst.exists():
    sys.exit(f"{dst} já existe: apagar antes, se for mesmo para refazer")
shutil.copytree(src / folder, dst, ignore=shutil.ignore_patterns(disc_only))
if slug == "ed3":
    shutil.copytree(src / "WAVE", dst / "WAVE")
print(slug, sum(1 for p in dst.rglob("*") if p.is_file()), "arquivos")
