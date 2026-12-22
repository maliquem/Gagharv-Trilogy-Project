"""Junta o inglês aprovado e grava nas cópias de teste. O que ainda não foi traduzido fica em japonês, menos nome igual ao da tabela.
  python -X utf8 tools/junta.py <jogo>    traducao/<jogo>/en/*.tsv -> work/teste/<jogo>_textos.json -> work/teste/<jogo>
"""
import json, re, shutil, subprocess, sys

import lote, nomes

j = sys.argv[1]
J, T = lote.Jogo(j), lote.RAIZ / "work/teste"
tabela = {k: r["ingles"] for k, r in nomes.do_jogo(j).items()} | J.rot
textos, tabelados = dict(J.pronto), 0
for x in (x for xs in J.cenas.values() for x in xs):
    if x["id"] in textos: continue
    tags, nome = re.fullmatch(r"((?:\{\w+\})*)(.*)", x["source"], re.S).groups()
    en, lim = tabela.get(nome.strip()), J.limite(x)
    if en and not (lim and len(en) > lim[0]): textos[x["id"]] = tags + en; tabelados += 1
(T / f"{j}_textos.json").write_text(json.dumps(textos, ensure_ascii=False), "utf-8")
print(j, len(J.pronto), "falas aprovadas,", tabelados, "nomes da tabela")
saida = T / f"{j}_saida"
r = subprocess.run([sys.executable, "-X", "utf8", "-I", str(lote.RAIZ / f"tools/{j}/insert.py"), str(T / f"{j}_textos.json"), str(saida)])
if r.returncode: sys.exit(r.returncode)
shutil.copytree(saida, T / j, dirs_exist_ok=True)
print("gravado em", T / j)
