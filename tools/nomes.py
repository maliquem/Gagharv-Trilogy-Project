"""Fecha a tabela de nomes da trilogia: listas dos leitores + decisões -> traducao/serie/nomes.tsv.
  python -X utf8 tools/nomes.py          grava e lista o que ainda diverge sem decisão
A decisão (traducao/serie/decisoes.tsv) vence. Sem ela: a grafia mais votada; no empate, a do leitor que viu o nome em cena."""
import collections, csv, re, sys, unicodedata
from pathlib import Path

R = Path(__file__).resolve().parents[1]
SERIE = R / "traducao/serie"
LOTE = {"ed3_nomes_p3.tsv", "ed4_nomes_p5.tsv"}  # tabelas do jogo romanizadas em lote, sem ver a cena
TITULO = [(r"村長$", r"^(Chief|Village Head|Village Chief|Elder) ", "Mayor "), (r"(じいさん|爺さん|老人)$", r"^(Old Man|Grandpa|Elder) ", "Old "),
          (r"(婆さん|ばあさん)$", r"^(Old Woman|Old Lady|Old) ", "Granny "), (r"街道$", r" (Highway|Route)$", " Road")]


def limpa(jp, en):
    en = unicodedata.normalize("NFKD", en.replace("’", "'")).encode("ascii", "ignore").decode().strip()
    en = re.sub(r"^(the|a|an) |\s*\([^)]*\)", "", en, flags=re.I).strip()
    for j, de, para in TITULO:
        if re.search(j, jp): en = re.sub(de, para, en)
    return en


def tabela(p):
    with open(p, encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def junta():
    dec = {r["japones"]: r for r in tabela(SERIE / "decisoes.tsv")}
    votos, dados = collections.defaultdict(list), collections.defaultdict(lambda: [set(), set(), set()])
    for p in sorted((R / "docs/leitura").glob("ed?_nomes_p?.tsv")):
        for r in tabela(p):
            jp = (r["japones"] or "").strip()
            if not jp: continue
            if r.get("ingles_sugerido"): votos[jp].append((limpa(jp, r["ingles_sugerido"]), p.name in LOTE))
            d = dados[jp]
            d[0].add(p.name[:3]); d[1].add((r.get("tipo") or "").strip())
            if (g := (r.get("gênero") or "").strip()) in ("m", "f"): d[2].add(g)
    out, aberto = [], []
    for jp in sorted(set(votos) | set(dec)):
        jogos, tipos, gen = dados[jp]
        if jp in dec: en, nota = dec[jp]["ingles"], dec[jp]["nota"]
        else:
            conta = collections.Counter(e for e, _ in votos[jp] if e)
            if not conta: continue
            cena = {e for e, lote in votos[jp] if not lote}
            en, nota = max(conta, key=lambda e: (conta[e], e in cena)), ""
            if len({re.sub(r"\W", "", e).lower() for e in conta}) > 1: aberto.append((jp, en, dict(conta)))
        genero = "/".join(sorted(gen))
        out.append((jp, en, "; ".join(x for x in (nota, ",".join(sorted(tipos - {""})), genero and f"gênero {genero}", ",".join(sorted(jogos))) if x)))
    return out, aberto


if __name__ == "__main__":
    out, aberto = junta()
    ruim = [x for x in out if not x[1] or not x[1].isascii()]
    assert not ruim, ruim
    with open(SERIE / "nomes.tsv", "w", encoding="utf-8", newline="\n") as f:
        f.write("japones\tingles\tnota\n" + "".join("\t".join(x) + "\n" for x in out))
    print(len(out), "nomes;", len(aberto), "sem decisão")
    for x in aberto if "-v" in sys.argv else []: print(*x)
    mesmo = collections.defaultdict(list)
    for jp, en, n in out:
        if "pessoa" in n or "lugar" in n: mesmo[en.lower()].append(jp)
    for en, j in mesmo.items() if "-v" in sys.argv else []:
        if len(j) > 1: print("mesmo inglês", en, j)
