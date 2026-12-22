"""Roteiro legível para leitura: work/leitura/<jogo>_<n>.txt, partes de até 60 mil letras.
Cada linha: número na cena, falante, texto. Repetida de outra cena ("igual a" nas notas) fica de fora.
usage: python tools/leitura.py <jogo>"""
import json, re, sys
from pathlib import Path

R = Path(__file__).resolve().parent.parent
LETRA = re.compile(r"[\u3040-\u30ff\u4e00-\u9fff]")
jogo = sys.argv[1]
out = R / "work/leitura"
out.mkdir(parents=True, exist_ok=True)
for p in out.glob(f"{jogo}_*.txt"): p.unlink()
partes, n = [[]], 0
for f in sorted((R / "traducao" / jogo / "extracted/scenes").glob("*.json")):
    linhas = [x for x in json.loads(f.read_text("utf-8")) if "igual a" not in x["notes"]]
    if not linhas: continue
    k = sum(len(LETRA.findall(x["source"])) for x in linhas)
    if n and n + k > 60000: partes.append([]); n = 0
    n += k
    partes[-1].append(f"# {f.stem} ({re.search(r'cat=(\w+)', linhas[0]['notes'])[1]})")
    partes[-1] += [f"{x['id'][-3:]} {x.get('speaker') or '-'}: {x['source'].replace('{N}', ' ')}" for x in linhas]
for i, p in enumerate(partes, 1): (out / f"{jogo}_{i}.txt").write_text("\n".join(p) + "\n", "utf-8")
print(jogo, len(partes), "partes")
