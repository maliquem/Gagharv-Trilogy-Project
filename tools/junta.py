"""Junta o inglês aprovado e grava nas cópias de teste. O que ainda não foi traduzido fica em japonês, menos nome igual ao da tabela.
  python -X utf8 tools/junta.py <jogo>    traducao/<jogo>/en/*.tsv -> work/teste/<jogo>_textos.json -> work/teste/<jogo>
No fim, sai com erro se alguma linha ficou sem tradução ou se o nome da tabela não coube; as cópias de teste ficam gravadas mesmo assim.
"""
import json, os, re, shutil, subprocess, sys
from pathlib import Path

import lote, nomes

j = sys.argv[1]
J, T = lote.Jogo(j), lote.RAIZ / "work/teste"
tabela = {k: r["ingles"] for k, r in nomes.do_jogo(j).items()} | J.rot
textos, tabelados, faltam = dict(J.pronto), 0, []
for x in (x for xs in J.cenas.values() for x in xs):
    if x["id"] in textos: continue
    tags, nome = re.fullmatch(r"((?:\{\w+\})*)(.*)", x["source"], re.S).groups()
    en, lim = tabela.get(nome.strip()), J.limite(x)
    if en and not (lim and len(en) > lim[0]): textos[x["id"]] = tags + en; tabelados += 1
    else: faltam.append(x["id"])
(T / f"{j}_textos.json").write_text(json.dumps(textos, ensure_ascii=False), "utf-8")
print(j, len(J.pronto), "falas aprovadas,", tabelados, "nomes da tabela,", len(faltam), "sem tradução ou recusadas")
saida = T / f"{j}_saida"
# o que uma rodada anterior gravou não pode ir no pacote desta; .ovl e .avi são de outros geradores
dentro = [Path(p) / n for p, pastas, arquivos in os.walk(saida) for n in pastas + arquivos]
if ligadas := [str(p) for p in (saida, *saida.parents, *dentro) if p.is_junction() or p.is_symlink()]: sys.exit(f"ligação para outra pasta, não apago nada: {', '.join(ligadas)}")
for p in dentro:
    if p.is_file() and p.suffix.lower() not in (".ovl", ".avi"): p.unlink()
r = subprocess.run([sys.executable, "-X", "utf8", "-I", str(lote.RAIZ / f"tools/{j}/insert.py"), str(T / f"{j}_textos.json"), str(saida)])
if r.returncode: sys.exit(r.returncode)
shutil.copytree(saida, T / j, dirs_exist_ok=True)
print("gravado em", T / j)
if faltam: sys.exit(f"{j}: {len(faltam)} linhas sem tradução ou recusadas: {', '.join(faltam[:10])}")
