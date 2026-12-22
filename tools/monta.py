"""Monta a Bíblia de um jogo: fichas dos leitores + tabela de nomes + parte editorial.
  python -X utf8 tools/monta.py <jogo>...   grava cenas.tsv e biblia.json em traducao/<jogo>; avisos em work/biblia/<jogo>_avisos.txt
Parte editorial (traducao/<jogo>/editorial.json, escrita à mão): bible, voices (troca campos por speaker_id), relations, callbacks (lista final),
glossary (extra), duvidas. Nome em inglês só muda em traducao/serie/decisoes.tsv; refazer é rodar de novo."""
import collections, json, re, sys
import lote as L
from nomes import R, do_jogo, tabela

CAT = [("character", "pessoa|figurante|alcunha|falante|grupo de falas"), ("location", "lugar|cidade|vila|pa[ií]s|castelo|ilha|lago|posto|cordilheira|loja|constru|continente|mundo"),
       ("creature", "monstro|criatura|inimigo|animal"), ("skill", "magia|golpe|habilidade|feiti"), ("faction", "organiza|povo|grupo|bando"),
       ("title", "obra|livro|t[ií]tulo|can|cargo"), ("item", "item|objeto|artefato|navio|moeda|arma|equip|rel[ií]quia|nave")]


def categoria(nota):
    return next((c for c, r in CAT if re.search(r, nota, re.I)), "concept")


def junta(jogo, tipo):
    out = []
    for p in sorted((R / "docs/leitura").glob(f"{jogo}_{tipo}_p?.tsv")):
        out += [{**r, "_p": p.stem[-1]} for r in tabela(p)]
    return out


def monta(j):
    cenas = {p.stem: L.le(p) for p in sorted((R / "traducao" / j / "extracted/scenes").glob("*.json"))}
    for x in (x for c in cenas.values() for x in c): x["speaker"] = (x.get("speaker") or "").strip()
    plano = lambda s: re.sub(r"\{N\}|\s", "", s)
    tudo = "\n".join(plano(t) for c in cenas.values() for x in c for t in (x["source"], x["speaker"]))
    aviso = []
    # cenas.tsv: uma linha por cena, na ordem da história
    linhas, dono = {}, {}
    for r in junta(j, "cenas"):
        if r["cena"] not in cenas: aviso.append(f"cena não existe: {r['cena']}"); continue
        if r["cena"] in linhas: aviso.append(f"cena em duas partes: {r['cena']}"); continue
        linhas[r["cena"]], dono[r["cena"]] = r, r["_p"]
    for c, x in cenas.items():   # o leitor não viu: todas as linhas repetem outra cena
        if c not in linhas and all("igual a" in y["notes"] for y in x):
            igual = re.search(r"igual a (\w+)_\d+", x[0]["notes"])[1]
            linhas[c] = {**linhas[igual], "cena": c, "nota": f"Same lines as {igual}, shown again."} if igual in linhas else None
            if not linhas[c]: del linhas[c]
    aviso += [f"cena sem ficha: {c}" for c, x in cenas.items() if c not in linhas and any(y.get("speaker") or re.search(r"cat=(dialogo|cutscene)", y["notes"]) for y in x)]
    ordem = sorted(linhas.values(), key=lambda r: (int(r["ordem"]), r["cena"]))
    with open(R / "traducao" / j / "cenas.tsv", "w", encoding="utf-8", newline="\n") as f:
        f.write("cena\tordem\tarco\tlugar\tchave\tnota\n")
        for n, r in enumerate(ordem, 1):
            f.write("\t".join([r["cena"], str(n), r["arco"], r["lugar"], r["chave"], (r["nota"] or "").strip()]) + "\n")
    # vozes: vale a ficha de quem leu mais falas da pessoa; as notas se somam
    nomes = do_jogo(j)
    falas = collections.Counter((x["speaker"], dono.get(c)) for c, v in cenas.items() for x in v if x.get("speaker"))
    fichas = collections.defaultdict(list)
    for r in junta(j, "vozes"): fichas[r["falante"].strip()].append(r)
    vozes = []
    for f, rs in fichas.items():
        rs.sort(key=lambda r: -falas[f, r["_p"]])
        if f not in nomes: aviso.append(f"falante fora de nomes.tsv: {f}"); continue
        g = collections.Counter(r["genero"] for r in rs if r["genero"] in "mf" and r["genero"])
        if len(g) > 1: aviso.append(f"gênero em conflito: {f} {dict(g)}")
        a = rs[0]
        nota = "; ".join(dict.fromkeys(x for x in [a["idade"], *(r["nota"] for r in rs)] if x))
        vozes.append({"speaker_id": f, "display_name_en": nomes[f]["ingles"], "formality": a["registro"], "vocabulary": "", "cadence": a["cadencia"], "verbal_tics": [],
                      "pronouns_cjk": a["pronome"] or "", "uses_en_contractions": not re.search(r"no contractions|without contractions", (a["registro"] or "") + (a["cadencia"] or ""), re.I),
                      "signature_lines_en": [], "notes": nota, "grammatical_gender": {"m": "masculine", "f": "feminine"}.get(g.most_common(1)[0][0] if g else "", "unknown")})
    soma = collections.Counter()
    for (f, _), n in falas.items(): soma[f] += n
    aviso += [f"{n} falas sem ficha de voz: {f}" for f, n in soma.most_common() if n >= 8 and f not in fichas]
    aviso += [f"falante sem nome em inglês: {f} ({n})" for f, n in soma.items() if f not in nomes]
    vozes.sort(key=lambda v: -soma[v["speaker_id"]])
    # glossário: todo nome da tabela que aparece neste jogo
    gloss = [{"source": s, "aliases": [], "en": r["ingles"], "category": categoria(r["nota"]), "notes": r["nota"]} for s, r in nomes.items() if L.tem(s, tudo)]
    ecos = {}
    for r in junta(j, "ecos"):
        k = plano(r["japones"])
        if k not in tudo: aviso.append(f"eco não está no roteiro: {r['japones']}"); continue
        if k in ecos and ecos[k]["canonical_en"] != r["ingles_sugerido"]: aviso.append(f"eco com dois ingleses: {r['japones']} | {ecos[k]['canonical_en']} | {r['ingles_sugerido']}"); continue
        ecos[k] = {"id": f"cb_{len(ecos) + 1:03}", "kind": r["tipo"], "trigger_phrases": [r["japones"]], "origin_scene_id": re.split(r"[,; ]+", r["ids"])[0].rsplit("_", 1)[0], "canonical_en": r["ingles_sugerido"], "notes": r["nota"] or ""}
    ed = L.le(q) if (q := R / "traducao" / j / "editorial.json").exists() else {}
    por = {v["speaker_id"]: v for v in vozes}
    for v in ed.get("voices", []):
        s = v["speaker_id"]
        if s not in nomes: aviso.append(f"voz editorial fora de nomes.tsv: {s}"); continue
        if s not in por:
            por[s] = {"speaker_id": s, "formality": "", "vocabulary": "", "cadence": "", "verbal_tics": [], "pronouns_cjk": "", "uses_en_contractions": True,
                      "signature_lines_en": [], "notes": "", "grammatical_gender": "unknown"}
            vozes.append(por[s])
        por[s].update(v, display_name_en=nomes[s]["ingles"])
    for c in ed.get("callbacks", []):
        aviso += [f"eco editorial não está no roteiro: {t}" for t in c["trigger_phrases"] if plano(t) not in tudo]
    estilo = L.le(R / "traducao/serie/estilo.json")  # escolha dela, igual nos três jogos
    if ed.get("bible"): ed["bible"].update(prose_guidelines=estilo["prose"] + " " + ed["bible"]["prose_guidelines"], style_anchors=estilo["anchors"] + ed["bible"]["style_anchors"])
    b = {"bible": ed.get("bible", {}), "voices": vozes, "relations": ed.get("relations", []), "callbacks": ed.get("callbacks") or list(ecos.values()),
         "glossary": gloss + ed.get("glossary", []), "duvidas": ed.get("duvidas", [])}
    aviso_em = R / "work/biblia" / f"{j}_avisos.txt"
    aviso_em.parent.mkdir(parents=True, exist_ok=True)
    p = R / "traducao" / j / "biblia.json"
    p.write_text(json.dumps(b, ensure_ascii=False, indent=1), "utf-8")
    print(f"{j}: {len(linhas)} cenas, {len(vozes)} vozes, {len(ecos)} ecos, {len(gloss)} termos; {len(aviso)} avisos")
    for c, n in collections.Counter(a.split(":")[0].lstrip("0123456789 ") for a in aviso).items(): print("  ", n, c)
    aviso_em.write_text("\n".join(aviso), "utf-8")


if __name__ == "__main__":
    for j in sys.argv[1:] or sys.exit(__doc__): monta(j)
