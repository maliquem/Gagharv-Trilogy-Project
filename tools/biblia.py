"""Bíblias: confere e grava no gametrans.
  python tools/biblia.py confere [jogo...]   regras do docs/PEDIDO_BIBLIA.md, nomes.tsv e coerência entre jogos
  python tools/biblia.py envia <jogo>...     confere e grava (o gametrans apaga os passos das cenas ligadas ao que mudou:
                                             rodar sem agente gravando e reenviar os lotes com tools/lote.py envia)"""
import collections, csv, json, re, subprocess, sys
import lote as L

R = L.RAIZ / "traducao"
CJK = L.CJK


def serie():
    out = {}
    with open(R / "serie/nomes.tsv", encoding="utf-8-sig", newline="") as f:
        for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE):
            for s in r["japones"].split("/"): out[s.strip()] = r["ingles"]
    return out


def igual(a, b):
    """Artigo e maiúscula inicial não contam; 'Curtis Kingdom' vale para 'Curtis'."""
    t = lambda s: re.sub(r"^(the|a|an) ", "", s.lower().strip())
    return t(a) == t(b) or t(b) in t(a)


def confere(j):
    b, e, a = L.le(R / j / "biblia.json"), [], []
    cenas = {p.stem: L.le(p) for p in sorted((R / j / "extracted/scenes").glob("*.json"))}
    plano = lambda s: re.sub(r"\{N\}|\s", "", s)
    tudo = "\n".join(plano(x["source"]) for c in cenas.values() for x in c)
    falas = collections.Counter(x["speaker"].strip() for c in cenas.values() for x in c if x.get("speaker"))
    vozes = [v["speaker_id"] for v in b["voices"]]
    fontes = [s for g in b["glossary"] for s in [g["source"], *g.get("aliases", [])]]
    for nome, lista in (("voices", vozes), ("glossary", fontes)):
        e += [f"{nome}: {s} repetido" for s, n in collections.Counter(lista).items() if n > 1]
    for g in b["glossary"]:
        if not g["en"].strip() or CJK.search(g["en"]) or not g["en"].isascii(): e.append(f"glossary {g['source']}: inglês ruim '{g['en']}'")
    for v in b["voices"]:
        if CJK.search(v["display_name_en"]) or not v["display_name_en"].isascii(): e.append(f"voices {v['speaker_id']}: {v['display_name_en']}")
    e += [f"falante com {n} falas sem voz: {f}" for f, n in falas.items() if n >= 8 and f not in vozes]
    a += [f"falante sem nome em inglês: {f} ({n})" for f, n in falas.items() if f not in vozes and f not in fontes]
    e += [f"callback {c['id']}: não achei '{t}'" for c in b["callbacks"] for t in c["trigger_phrases"] if plano(t) not in tudo]
    for v in b["voices"] + b["relations"] + b["glossary"] + b["callbacks"]:
        for campo in ("en", "display_name_en", "address_en", "canonical_en", "signature_lines_en"):
            for s in ([v[campo]] if isinstance(v.get(campo), str) else v.get(campo) or []):
                e += [f"{m}: {s}" for r, m in L.PROIBIDO if re.search(r, s)]
    with open(R / j / "cenas.tsv", encoding="utf-8-sig", newline="") as f:
        T = [r["cena"] for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE)]
    e += [f"cenas.tsv: {c} não existe" for c in T if c not in cenas]
    e += [f"cenas.tsv: faltou {c}" for c, x in cenas.items() if c not in T and any(L.re.search(r"cat=(dialogo|cutscene)", y["notes"]) or y.get("speaker") for y in x)]
    por_en = collections.defaultdict(set)
    for g in b["glossary"]: por_en[g["en"].lower(), g["category"]].add(g["source"])
    a += [f"mesmo inglês '{k[0]}': {' / '.join(s)}" for k, s in por_en.items() if len(s) > 1]
    nomes = {s: g["en"] for g in b["glossary"] for s in [g["source"], *g.get("aliases", [])]} | {v["speaker_id"]: v["display_name_en"] for v in b["voices"]}
    S = serie()
    e += [f"nomes.tsv diz {s} = {S[s]}; aqui {n}" for s, n in nomes.items() if s in S and not igual(n, S[s])]
    e += [f"nome comum da trilogia aparece no roteiro e falta na Bíblia: {s} = {S[s]}" for s in S if s not in nomes and L.tem(s, tudo)]
    print(f"{j}: {len(b['voices'])} vozes, {len(b['relations'])} relações, {len(b['callbacks'])} ecos, {len(b['glossary'])} termos, {len(b['duvidas'])} dúvidas; {len(e)} erros, {len(a)} avisos")
    for x in e[:60]: print("  ERRO", x)
    for x in a[:40]: print("  aviso", x)
    return b, e, nomes


def envia(j, b):
    msg = [("initialize", {"protocolVersion": "2024-11-05", "capabilities": {}, "clientInfo": {"name": "biblia", "version": "1"}}),
           ("tools/call", {"name": "bible_sync", "arguments": {"project_dir": str(R / j), **{k: b[k] for k in ("bible", "voices", "relations", "callbacks")}}}),
           ("tools/call", {"name": "glossary_upsert", "arguments": {"project_dir": str(R / j), "entries": b["glossary"]}})]
    r = subprocess.run(["gametrans", "mcp"], input="".join(json.dumps({"jsonrpc": "2.0", "id": i, "method": m, "params": p}, ensure_ascii=False) + "\n" for i, (m, p) in enumerate(msg)),
                       capture_output=True, text=True, encoding="utf-8", timeout=600)
    L_ = [json.loads(x) for x in r.stdout.splitlines() if x.startswith("{")]
    ruim = [x for x in L_ if "error" in x or x["result"].get("isError")]
    if ruim or len(L_) != 3: sys.exit(json.dumps(ruim or r.stderr[-500:], ensure_ascii=False)[:1500])
    print(j, "gravado:", json.dumps(L_[2]["result"], ensure_ascii=False)[:200])


if __name__ == "__main__":
    if sys.argv[1:2] not in (["confere"], ["envia"]): sys.exit(__doc__)
    jogos = sys.argv[2:] or [j for j in L.JOGOS if (R / j / "biblia.json").exists()]
    res = {j: confere(j) for j in jogos}
    onde = collections.defaultdict(dict)
    for j, (_, _, n) in res.items():
        for s, en in n.items(): onde[s][j] = en
    for s, d in onde.items():
        if len({re.sub(r"^the ", "", x.lower()) for x in d.values()}) > 1: print("  entre jogos", s, d)
    ecos = collections.defaultdict(dict)  # mesma frase, canção ou lenda em dois jogos: um inglês só
    for j, (b, _, _) in res.items():
        for c in b["callbacks"]:
            for t in c["trigger_phrases"]: ecos[re.sub(r"\{N\}|\s", "", t)][j] = c["canonical_en"]
    for t, d in ecos.items():
        if len(set(d.values())) > 1: print("  eco entre jogos", t, d)
    if sys.argv[1] == "envia":
        if any(e for _, e, _ in res.values()): sys.exit("corrigir os erros antes de gravar")
        for j, (b, _, _) in res.items(): envia(j, b)
    sys.exit(any(e for _, e, _ in res.values()))
