"""Lotes de tradução por cena, com os três passos do gametrans em arquivos.
  python tools/lote.py prepara <jogo> [letras_por_lote]    cria work/lotes/<jogo>/<NNN>/{contexto.md,origem.tsv,cenas.json}
  python tools/lote.py confere <jogo> <lote> <passo>       valida o arquivo do passo (1, 2 ou 3) sem gravar
  python tools/lote.py envia   <jogo> <lote> <passo>       valida e grava no gametrans
  python tools/lote.py aplica  <jogo> <lote>               põe no passo2.tsv cada "Sugestão: ..." do passo3.json e mostra antes e depois
  python tools/lote.py estado                              lotes prontos por jogo e passo
  python tools/lote.py repete  <jogo>                      falas de original idêntico (10+ letras) e inglês diferente, entre os lotes
  python tools/lote.py iguala  <jogo> [id ...] [+id ...]   copia a primeira versão para as repetidas; "id" fica como está, "+id" é o modelo do grupo
  python tools/lote.py teste                               autoteste das checagens
Falas: lotes 001, 002... Itens, menus, mapas e batalha: lotes U01, U02... Texto desenhado nas imagens: lote I01 (tools/imagens.py)
Passo 1: passo1.json  [{scene_id, summary, tone_profile, beats, invariants, cjk_notes}]
Passo 2: passo2.tsv   id<TAB>inglês
Passo 3: passo3.json  [{scene_id, approved, summary, issues:[{line_id, kind, detail, blocks_approval}]}]"""
import collections, csv, json, os, pathlib, re, shutil, subprocess, sys, tempfile, textwrap, time
from americano import americano

sys.stdout.reconfigure(encoding="utf-8")
RAIZ = pathlib.Path(__file__).resolve().parents[1]
LOTES = RAIZ / "work/lotes"
JOGOS = ["ed3", "ed4", "ed5"]
CJK = re.compile(r"[\u3005-\u3007\u3040-\u30ff\u4e00-\u9fff\uff66-\uff9f]")
KATA = re.compile(r"[\u30a1-\u30fa\u30fc]+")
FALA = {"dialogo", "cutscene"}
PARTE = 40  # o gametrans divide cenas maiores que isto em _p001, _p002...
MODELO = "claude-sonnet"
PROIBIDO = [
    (r"\b(Big|Elder|Older|Little|Senior|Junior) (Brother|Sister)\b(?! of)", "tratamento de parentesco ao pé da letra"),
    (r"\b(Onii|Onee|Nii|Nee|Senpai|Sensei)\b|\b[A-Z]\w+-(san|sama|kun|chan|dono|sensei)\b", "honorífico"),
    (r"\b([Oo]kay|ok)\b|~", "sem 'okay' e sem '~'"),
    (r"\b(grey|(colou|honou|favou|neighbou|armou|rumou|labou|splendou|harbou|humou)r\w*|practis\w+|defence|jewellery|marvellous"
     r"|centre|theatre|(real|recogn|apolog)is(e|ed|es|ing)|travell(er|ing|ed)\w*)\b", "grafia americana"),
]


def le(p): return json.loads(pathlib.Path(p).read_text("utf-8"))

MANIA = re.compile(r"\b(on earth|in blazes|no help for it|(can't|cannot|couldn't) be helped|nothing for it|unforgivable|(can't|cannot|won't|never) (be )?forgiven?"
                   r"|to think (that )?|either way|hu hu|ho ?ho ?ho|hee ?hee|is it\.\.\.)(?!\w)", re.I)  # só avisa: às vezes é a frase certa


def codigos(t):
    """Etiquetas que o inglês precisa manter; {N} é quebra de linha, refeita na reinserção; {Xhh} é lixo do original."""
    return sorted(c for c in re.findall(r"\{[^}]*\}|%[-+0-9.]*l?[a-zA-Z]", t) if c != "{N}" and not c.startswith("{X"))


def abre(x):
    """-> (etiquetas, nome em japonês, etiquetas, fala), quando o nome vai dentro do texto: [nome]fala."""
    m = re.match(r"((?:\{[^}]*\})*)\[([^\]]+)\]((?:\{[^}]*\})*)\s*", x["source"]) if x.get("speaker") else None
    if not m or m[2].strip() != x["speaker"].strip(): return "", "", "", x["source"]
    return m[1], m[2].strip(), m[3], x["source"][m.end():]


def tsv(p):
    out, erros = {}, []
    for n, l in enumerate(p.read_text("utf-8-sig").splitlines(), 1):
        if not l.strip() or l.startswith("#"): continue
        c = l.split("\t")
        if len(c) != 2: erros.append(f"linha {n}: esperava id<TAB>texto"); continue
        if c[0] in out: erros.append(f"{c[0]}: repetido")
        out[c[0]] = c[1] if c[0].startswith("exe_") else c[1].strip()  # nos programas o espaço da ponta cola ou alinha pedaços
        if not c[0].startswith("exe_"): out[c[0]] = re.sub(r"\.{4,}|(?<!\.)\.\.(?!\.)", "...", out[c[0]])  # o original usa "..", "......"
    return out, erros


class Jogo:
    def __init__(self, j):
        self.j, self.dir = j, RAIZ / "traducao" / j
        self.b = le(self.dir / "biblia.json")
        self.en = {s: g["en"] for g in self.b["glossary"] for s in [g["source"], *g.get("aliases", [])]}
        self.voz = {v["speaker_id"]: v for v in self.b["voices"]}
        self.cenas = {p.stem: le(p) for p in sorted((self.dir / "extracted").glob("[si][cm]*/*.json"))}  # scenes e imagens
        f = self.dir / "limites.json"
        self.lim = {k: v for k, v in le(f).items() if v and all(v)} if f.exists() else {}
        with open(self.dir / "cenas.tsv", encoding="utf-8-sig", newline="") as f:
            self.tsv = {r["cena"]: r for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE)}
        f = self.dir / "rotulos.tsv"  # japonês<TAB>forma curta do nome, só para a lista ou o menu onde o nome inteiro não cabe
        self.rot = dict(l.split("\t")[:2] for l in f.read_text("utf-8").splitlines() if l) if f.exists() else {}
        self.pronto = {}  # inglês já aprovado, por id
        for p in sorted((self.dir / "en").glob("*.tsv")): self.pronto.update(tsv(p)[0])

    def cat(self, x): return re.search(r"cat=(\w+)", x.get("notes", ""))[1]

    def fala(self, c): return any(self.cat(x) in FALA or x.get("speaker") for x in self.cenas[c])

    def limite(self, x):
        """A caixa da nota (balao, carta...) vale mais que a categoria."""
        k = re.search(r"caixa=(\w+)", x.get("notes", ""))
        k = k and next((n for n in (k[1], f"dialogo_{k[1]}") if n in self.lim), None)
        d = f"{self.cat(x)}_descricao"  # descrição tem campo maior que o nome
        l = self.lim.get(k or (d if d in self.lim and "descri" in x["notes"] else self.cat(x)))
        mb = re.search(r"max_bytes=(\d+)", x.get("notes", ""))
        if mb and self.cat(x) in ("nome", "item", "habilidade", "monstro", "mapa") and (not l or int(mb[1]) < l[0]): l = [int(mb[1]), 1]
        return l

    def nome(self, f):
        e = self.voz[f]["display_name_en"] if f in self.voz else self.en.get(f)
        return e and e[0].upper() + e[1:]

    def completo(self, x, ingles):
        """Fala como vai para o jogo, com o nome em inglês de volta no lugar."""
        a, f, z, _ = abre(x)
        return f"{a}[{self.nome(f) or sys.exit(f'falante sem nome em inglês: {f}')}]{z}{ingles}" if f else ingles

    def ordem(self):
        def chave(c):
            try: return float(self.tsv[c]["ordem"])
            except (KeyError, ValueError): return 1e9
        return sorted(self.cenas, key=chave)


def prepara(j, teto=16000):
    J = Jogo(j)
    sem_nome = collections.Counter()
    for pre, dig, grupo in (("", 3, [c for c in J.ordem() if J.fala(c)]), ("U", 2, [c for c in J.ordem() if not J.fala(c) and not c.startswith("imagens_")]),
                            ("I", 2, [c for c in J.ordem() if c.startswith("imagens_")])):
        lotes, n = [[]], 0
        for c in grupo:
            h = sum(len(CJK.findall(x["source"])) for x in J.cenas[c])
            if lotes[-1] and n + h > teto: lotes.append([]); n = 0
            lotes[-1].append(c); n += h
        for i, cenas in enumerate(filter(None, lotes), 1):
            d = LOTES / j / f"{pre}{i:0{dig}}"
            d.mkdir(parents=True, exist_ok=True)
            out, fal, txt = [], collections.Counter(), []
            for c in cenas:
                r = J.tsv.get(c, collections.defaultdict(str))
                out.append(f"## {c}\t{r['lugar']}\t{'KEY SCENE' if r['chave'] == 'sim' else ''}\t{r['nota']}")
                for x in J.cenas[c]:
                    f, k = (x.get("speaker") or "").strip(), J.cat(x)
                    if f and f not in J.voz and f not in J.en: sem_nome[f] += 1
                    fal[f] += 1; txt.append(abre(x)[3])
                    for r in re.findall(r"\[([^\]]+)\]", abre(x)[3]):
                        if r.strip() in J.voz: fal[r.strip()] += 1
                    m = J.limite(x)
                    lim = f" [{m[1]}x{m[0]}]" if m else ""
                    ctx = " ".join(p.strip() for p in x["notes"].split("|") if not re.match(r"\s*(file|cat|max_bytes)=", p))
                    out.append("\t".join([x["id"], f or "-", *([] if pre == "" else [k + lim + (f" ({ctx})" if ctx else "")]), abre(x)[3]]))
            (d / "origem.tsv").write_text("\n".join(out) + "\n", "utf-8")
            (d / "contexto.md").write_text(contexto(J, cenas, fal, "\n".join(txt)), "utf-8")
            (d / "cenas.json").write_text(json.dumps(cenas), "utf-8")
        print(j, {"": "falas", "U": "outros", "I": "imagens"}[pre], len(list(filter(None, lotes))), "lotes")
    print("falantes sem nome em inglês:", dict(sem_nome.most_common(40)))


def tem(s, plano):
    """Nome só em katakana não vale dentro de outra palavra: ルカ não é イルカ."""
    s = re.sub(r"\s", "", s)
    return bool(re.search(f"(?<![ァ-ヺー]){re.escape(s)}(?![ァ-ヺー])", plano)) if KATA.fullmatch(s) else s in plano


def contexto(J, cenas, fal, txt):
    b = J.b["bible"]
    plano = re.sub(r"\{N\}|\s", "", txt)
    o = [f"# Context for {J.j}, scenes {cenas[0]} to {cenas[-1]}", "", "## Tone", b["tone_overview"], b["era_setting"],
         "", "## Prose", b["prose_guidelines"], "", "## Contractions and address", b["en_contractions_policy"], b["cjk_honorifics_policy"],
         "", "## Never write", "; ".join(b["forbidden_anachronisms_en"] + b["custom_slop_blacklist_en"]),
         "", "## Technical notes", b["technical_rules"], "", "## Arc tones"]
    arcos = {J.tsv[c]["arco"] for c in cenas if c in J.tsv}
    o += [f"- {k}: {v}" for k, v in b["arc_tones"].items() if k in arcos]
    o += ["", "## Voices (Japanese label = English label)"]
    for f, n in fal.most_common():
        v = J.voz.get(f)
        if v:
            o.append(f"- {f} = {v['display_name_en']} ({v.get('grammatical_gender', '?')}). {v['formality']} {v['vocabulary']} {v['cadence']}"
                     f" Tics: {', '.join(v['verbal_tics'])}. {v['notes']}"
                     + (f" E.g. \"{v['signature_lines_en'][0]}\"" if n >= 5 and v["signature_lines_en"] else ""))
        elif f in J.en: o.append(f"- {f} = {J.en[f]}")
    o += ["", "## How they address each other"]
    o += [f"- {r['from_speaker']} -> {r['to_speaker']} [{r['arc_id']}]: {r['address_en']}. {r['tone']} {r['notes']}" for r in J.b["relations"]
          if r["from_speaker"] in fal and (r["to_speaker"] in fal or r["to_speaker"] in txt)]
    o += ["", "## Glossary (binding)"]
    for g in J.b["glossary"]:
        ss = [s for s in [g["source"], *g.get("aliases", [])] if tem(s, plano)]
        if ss: o.append(f"- {'/'.join(ss)} = {g['en']}" + (f" ({g['notes']})" if g.get("notes") else "")
                        + "".join(f". On a list or menu label ({r}), write exactly: {J.rot[r]}" for r in ss if r in J.rot))
    o += ["", "## Recurring lines (use this English exactly when the Japanese recurs)"]
    o += [f"- {' | '.join(c['trigger_phrases'])} = {c['canonical_en']} {c['notes']}" for c in J.b["callbacks"]
          if any(re.sub(r"\s", "", t) in plano for t in c["trigger_phrases"])]
    chave = lambda s: re.sub(r"\{N\}|\s", "", s)
    feito = {chave(abre(x)[3]): J.pronto[x["id"]] for L in J.cenas.values() for x in L if x["id"] in J.pronto}
    o += ["", "## Already translated elsewhere (same Japanese: reuse unless the speaker or situation differs)"]
    o += [f"- {s} = {feito[s]}" for s in dict.fromkeys(map(chave, txt.split("\n"))) if s in feito and len(s) > 3]
    o += ["", "## Open questions of the Bible that touch these scenes"]
    o += [f"- {d['assunto']}: {d['instrucao']}" for d in J.b["duvidas"] if any(c in json.dumps(d, ensure_ascii=False) for c in cenas)]
    f = J.dir / "amostra_estilo.md"
    if f.exists(): o += ["", "## Sample approved by the owner (tone reference only)", f.read_text("utf-8")]
    return "\n".join(o) + "\n"


def confere_ingles(fonte, s, limite=None):
    """-> (erros, avisos) de uma linha"""
    e, a = [], []
    if fonte.strip() and not s: e.append("vazio")
    if CJK.search(s): e.append(f"sobrou japonês: {s}")
    if not s.isascii(): e.append(f"letra fora do ASCII: {s}")
    # {P} a mais é permitido: reparte a fala em outro balão (jogos I e II)
    if codigos(fonte) != codigos(s) and codigos(fonte) != codigos(s.replace("{P}", "")): e.append(f"códigos diferentes {codigos(fonte)} x {codigos(s)}")
    for r, motivo in PROIBIDO:
        if m := re.search(r, s): e.append(f"{motivo}: '{m[0]}' em: {s}")
    if (am := americano(s)) != s: a.append(f"britanismo; em inglês americano: {am}")
    if m := MANIA.search(s): a.append(f"mania de tradução '{m[0]}': {s}")
    if limite:
        larg, lin = limite
        n = max(sum(len(textwrap.wrap(p, larg)) or 1 for p in re.sub(r"\{(?!N\})[^}]*\}", "", pag.removesuffix("{N}")).split("{N}")) for pag in s.split("{P}"))
        if n > lin: a.append(f"ocupa {n} linhas de {larg} letras, cabem {lin}: {s}")
    return e, a


def carrega(j, lote):
    J, d = Jogo(j), LOTES / j / lote
    cenas = le(d / "cenas.json")
    return J, d, cenas, {x["id"]: (c, x) for c in cenas for x in J.cenas[c]}


def placa(ja, en):
    """Placa de estrada: "West: Baloa, 603 milo" por linha. No original a direção vale para as linhas recuadas abaixo; o recuo se perde no inglês, então ela se repete."""
    if not re.search(r"(^|[\]}\s])[東西南北][\s・:：]", ja) or not re.search(r"[\d０-９]\s*ミロ", ja): return en
    out, dire = [], ""
    for l in en.split("{N}"):
        m = re.fullmatch(r"((?:\{\w+\})*)\s*(?:(North|South|East|West)\b[:\s]*)?(.*?)(?:[,\s]+([\d,]+) milo)?((?:\{\w+\})*)\s*", l)
        tag, d, nome, n, fim = m.groups()
        dire = d or dire
        out.append(f"{tag}{dire}: {nome}{f', {n} milo' if n else ''}{fim}" if nome and dire and (d or n) else l)
    return "{N}".join(out)


def deslocadas(ja, en, w=8):
    """-> posições em que o inglês parece uma linha fora do lugar: as marcas (! ? ... parêntese, item) e o tamanho casam melhor com a linha vizinha.
    Medido em 1.484 cenas aprovadas: pega 98% dos deslocamentos de 10 falas, com 1 alarme falso."""
    def m(s):
        t = re.sub(r"\{(?!ITEM|NUM)[^}]*\}", " ", s).strip()
        return "!" in t or "！" in t, "?" in t or "？" in t, bool(re.match(r"\.\.\.|・・", t)), bool(re.search(r"(\.\.\.|・・+|…)\W*$", t)), t[:1] in ("(", "（"), re.findall(r"\{(?:ITEM|NUM)\w*\}", t)
    S, T, n = [m(x) for x in ja], [m(x) for x in en], len(ja)
    def nota(k, o):
        if k + o < 0 or k + w + o > n: return -99
        return sum(sum(a == b for a, b in zip(S[q], T[q + o])) - 2 * (not .7 <= len(en[q + o].strip()) / max(1, len(ja[q].strip())) <= 5) for q in range(k, k + w))
    return [k for k in range(n - w + 1) if max(nota(k, 1), nota(k, -1)) >= nota(k, 0) + 4]


def confere(j, lote, passo):
    J, d, cenas, ids = carrega(j, lote)
    if passo == "2":
        t, e = tsv(d / "passo2.tsv")
        avisos = []
        e += [f"{i}: faltou" for i in ids if i not in t] + [f"{i}: não existe" for i in t if i not in ids]
        for i in [i for i in t if i in ids]:
            x = ids[i][1]
            er, av = confere_ingles(abre(x)[3], t[i], J.limite(x))
            if "{P}" not in x["source"] and re.search(r"[\w',]\{P\}", t[i]): avisos.append(f"{i}: balão trocado no meio da frase; enxugar para caber num só ou trocar em fim de frase: {t[i]}")
            if re.search(r"\{N\} +\S", t[i]) and not re.search(r"\{N\} +\S", x["source"]): e.append(f"{i}: espaço depois de {{N}} que o original não tem: {t[i]}")
            if x["source"].startswith("{N}{") and re.match(r"\{C\d+\}\{N\}", t[i]): e.append(f"{i}: o {{N}} do começo vem antes da cor, como no original: {t[i]}")
            if placa(x["source"], t[i]) != t[i]: e.append(f"{i}: placa de estrada, escrever assim: {placa(x['source'], t[i])}")
            r = J.rot.get(abre(x)[3].strip())
            if lote[0] == "U" and r and J.limite(x) and t[i].strip() != r: e.append(f"{i}: rótulo curto obrigatório: {r}")
            for m in av: (e if lote[0] == "U" and m.startswith("ocupa") else avisos).append(f"{i}: {m}")
            e += [f"{i}: {m}" for m in er]
            if i.startswith("exe_") and [x["source"][:1] == " ", x["source"][-1:] == " "] != [t[i][:1] == " ", t[i][-1:] == " "]: avisos.append(f"{i}: espaço na ponta difere do original: {x['source']!r} x {t[i]!r}")
        for c in cenas:
            L = [x for x in J.cenas[c] if x["id"] in t and x["source"].strip()]
            if q := deslocadas([x["source"] for x in L], [t[x["id"]] for x in L]): avisos.append(f"{L[q[0]]['id']}: as falas a partir daqui parecem deslocadas uma linha; conferir id a id")
        return J, d, cenas, t, e, avisos
    por, e = {x["scene_id"]: x for x in le(d / f"passo{passo}.json")}, []
    e += [f"{c}: faltou" for c in cenas if c not in por] + [f"{c}: não existe" for c in por if c not in cenas]
    resumos = collections.Counter(x.get("summary") for x in por.values())
    for c, x in por.items():
        for i in [n["line_id"] for n in x.get("cjk_notes", []) + x.get("issues", [])]:
            if ids.get(i, ("",))[0] != c: e.append(f"{c}: linha {i} não é desta cena")
        if passo == "1" and not (x.get("summary") and x.get("invariants") and x.get("tone_profile")): e.append(f"{c}: sem summary, invariants ou tone_profile")
        if passo == "3" and c in J.cenas:
            if x.get("approved") and any(k.get("blocks_approval") for k in x.get("issues", [])): e.append(f"{c}: aprovada com problema que bloqueia")
            # auditoria carimbada por script já aconteceu em outro projeto: o resumo tem de citar a linha mais arriscada
            if len(J.cenas[c]) >= 5 and not any(i["id"] in x.get("summary", "") for i in J.cenas[c]): e.append(f"{c}: o summary precisa citar a linha mais arriscada (id) e por que o inglês está certo")
            if resumos[x.get("summary")] > 1: e.append(f"{c}: summary repetido em outra cena")
    return J, d, cenas, por, e, []


def partes(J, c):
    L = [x for x in J.cenas[c] if x["source"].strip()]   # o banco não guarda linha em branco e corta depois de tirá-la
    if len(L) <= PARTE: return [(c, L)]
    # mesma regra de corte do gametrans (scanner.rs, make_chunked_flat_scenes)
    out, ini = [], 0
    while ini < len(L):
        fim = len(L)
        if fim - ini > PARTE:
            fim = duro = ini + PARTE
            for k in range(duro, ini + 27, -1):
                if L[k - 1].get("speaker") != L[k].get("speaker"):
                    if L[k - 1]["source"].rstrip()[-1:] in tuple("。！？.!?"): fim = k; break
                    if fim == duro: fim = k
        out.append((f"{c}_p{len(out) + 1:03}", L[ini:fim])); ini = fim
    return out


def solta(fonte, t):
    """O lint lê [Twice] como etiqueta, mas não lê [2回]; o espaço só vai para o banco. [HP] igual no original fica."""
    return re.sub(r"[\[<]\w+[\]>]", lambda m: m[0] if m[0] in fonte else f"{m[0][:-1]} {m[0][-1]}", t)


def envia(j, lote, passo):
    J, d, cenas, dado, e, _ = confere(j, lote, passo)
    if e: sys.exit("\n".join(e[:40]))
    p = subprocess.Popen(["gametrans", "mcp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
    n = 0

    def rpc(m, a):
        nonlocal n
        p.stdin.write(json.dumps({"jsonrpc": "2.0", "id": n, "method": m, "params": a}, ensure_ascii=False) + "\n"); p.stdin.flush(); n += 1
        return json.loads(p.stdout.readline())
    rpc("initialize", {"protocolVersion": "2024-11-05", "capabilities": {}, "clientInfo": {"name": "lote", "version": "1"}})
    ok, falha, lint = 0, [], []
    for c in cenas:
        for pid, L in partes(J, c):
            meus = {x["id"] for x in L}
            if passo == "1":
                x = dado[c]
                q = {"scene_id": pid, "source_lang": "ja", "summary": x["summary"], "tone_profile": x["tone_profile"],
                     "beats": [b for b in x.get("beats", []) if b.get("start_line_id") in meus and b.get("end_line_id") in meus],
                     "invariants": x["invariants"], "cjk_notes": [k for k in x.get("cjk_notes", []) if k["line_id"] in meus]}
            elif passo == "2": q = {"scene_id": pid, "target_lang": "en", "lines": {x["id"]: J.completo(x, solta(x["source"], dado[x["id"]])) for x in L}}
            else:
                x = dado[c]
                q = {"scene_id": pid, "target_lang": "en", "approved": x["approved"], "summary": x["summary"], "issues": [k for k in x.get("issues", []) if k["line_id"] in meus]}
            q["model_used"] = MODELO
            r = rpc("tools/call", {"name": "scene_submit_step", "arguments": {"project_dir": str(J.dir), "step": f"step{passo}", "payload": q}})
            if "error" in r or r["result"].get("isError"): falha.append(f"{pid}: {json.dumps(r, ensure_ascii=False)[:300]}"); continue
            ok += 1
            m = json.loads(r["result"]["content"][0]["text"]).get("lint", {})
            lint += [f"{nivel}\t{k['code']}\t{k['line_id']}\t{k['message']}" for nivel in ("hard_errors", "style_warnings") for k in m.get(nivel, []) if k["code"] != "HIGH_EXPANSION_RATIO"
                     and not ((t := re.search(r"expects '(.+)' in en", k["message"])) and passo == "2" and t[1].lower() in q["lines"].get(k["line_id"], "").lower())]
    p.stdin.close(); p.wait(60)
    print(f"{j} {lote} passo {passo}: {ok} partes gravadas, {len(falha)} recusadas, {len(lint)} avisos em lint.txt"); print("\n".join(falha[:20]))
    (d / "lint.txt").write_text("\n".join(lint), "utf-8")
    if not falha: (d / f"passo{passo}.ok").touch()
    if passo == "3" and not falha:  # work/ não vai para o git: a tradução aprovada fica em traducao/<jogo>/en
        if all(dado[c]["approved"] for c in cenas):
            (J.dir / "en").mkdir(exist_ok=True)
            (J.dir / "en" / f"{lote}.tsv").write_text("".join(f"{i}\t{t}\n" for i, t in tsv(d / "passo2.tsv")[0].items()), "utf-8", newline="\n")
            for a, z in (("passo1.json", f"{lote}.passo1.json"), ("passo3.json", f"{lote}.passo3.json")):
                (J.dir / "en" / z).write_bytes((d / a).read_bytes())
        else: print("há cenas reprovadas: corrigir o passo 2 e reauditar")
    if falha: sys.exit(1)


def aplica(j, lote):
    """O auditor relê o que mudou, atualiza o passo3.json e reenvia os passos 2 e 3."""
    d = LOTES / j / lote
    L = (d / "passo2.tsv").read_text("utf-8-sig").splitlines()
    onde = {l.split("\t")[0]: n for n, l in enumerate(L)}
    for x in le(d / "passo3.json"):
        for k in x.get("issues", []):
            i, _, novo = k["line_id"], *k["detail"].partition("Sugestão: ")[1:]
            if not novo.strip() or i not in onde: print(f"SEM SUGESTÃO\t{i}\t{k['detail'][:120]}"); continue
            velho = L[onde[i]].split("\t")[1]
            if i.startswith("exe_"):  # as pontas são alinhamento: ficam as que já estavam
                novo = velho[:len(velho) - len(velho.lstrip())] + novo.strip() + velho[len(velho.rstrip()):] if velho.strip() else velho
            else: novo = " ".join(novo.split())
            if velho != novo:
                L[onde[i]] = f"{i}\t{novo}"; print(f"{i}\n  - {velho}\n  + {novo}")
    (d / "passo2.tsv").write_text("\n".join(L) + "\n", "utf-8", newline="\n")


def repete(j):
    J, por = Jogo(j), collections.defaultdict(lambda: collections.defaultdict(list))
    fonte = {x["id"]: abre(x)[3] for c in J.cenas.values() for x in c}
    for p in sorted((LOTES / j).glob("*/passo2.tsv")):
        for i, t in tsv(p)[0].items():
            f = re.sub(r"[\s.!?]+|\{[^}]*\}", "", fonte.get(i, ""))
            if len(f) >= 10: por[f][" ".join(re.sub(r"\{[^}]*\}", " ", t).split())].append(f"{p.parent.name}:{i}")
    dif = {f: v for f, v in por.items() if len(v) > 1}
    for f, v in dif.items(): print(fonte[next(iter(v.values()))[0].split(":", 1)[1]]); print("\n".join(f"  {t}\t{', '.join(ids[:6])}" for t, ids in v.items()))
    print(j, len(dif), "originais com inglês diferente")


def iguala(j, *ids):
    """Só mexe no passo2.tsv; reenviar os passos 2 e 3 dos lotes listados no fim."""
    J, por, en, lote = Jogo(j), collections.defaultdict(list), {}, {}
    fonte = {x["id"]: abre(x)[3] for c in J.cenas.values() for x in c}
    limpa = lambda t: " ".join(re.sub(r"\{[^}]*\}", " ", t).split())
    pausa = lambda t: re.findall(r"\{D\d+\}", t)
    for p in sorted((LOTES / j).glob("*/passo2.tsv")):
        for i, t in tsv(p)[0].items():
            en[i], lote[i] = t, p.parent.name
            k = re.sub(r"[\s.!?]+|\{[^}]*\}", "", fonte.get(i, ""))
            if len(k) >= 10 and i not in ids: por[k].append(i)
    muda = {}
    for v in por.values():
        v.sort(key=lambda i: ("+" + i not in ids, i.startswith("cxx"), lote[i]))
        for i in v[1:]:
            if limpa(en[i]) == limpa(en[v[0]]): continue
            t = en[v[0]]
            if pausa(fonte[i]) != pausa(fonte[v[0]]):
                if pausa(fonte[i]): print("À MÃO", lote[i], i, en[i], "| modelo:", t); continue
                t = re.sub(r" ?\{D\d+\} ?", " ", t).strip()
            muda[i] = t
    for l in sorted({lote[i] for i in muda}):
        p = LOTES / j / l / "passo2.tsv"
        L = [f"{i}\t{muda[i]}" if (i := x.split("\t")[0]) in muda else x for x in p.read_text("utf-8-sig").splitlines()]
        p.write_text("\n".join(L) + "\n", "utf-8", newline="\n")
    print(len(muda), "falas igualadas nos lotes", *sorted({lote[i] for i in muda}))


def estado():
    for j in JOGOS:
        L = [d for d in sorted((LOTES / j).glob("*")) if (d / "cenas.json").exists()]
        print(j, len(L), "lotes;", "; ".join(f"passo {p}: {sum((d / f'passo{p}.ok').exists() for d in L)}" for p in "123"), "; aprovados:", len(list((RAIZ / "traducao" / j / "en").glob("*.tsv"))))


def teste():
    ja = ["はっ！？", "うん。", "本当か？", "・・・そうか。", "行こう！", "（まずい。）", "なに？", "すごい！", "だめだ。", "・・・・"]
    en = ["Huh!?", "Yeah.", "Really?", "...I see.", "Let's go!", "(Not good.)", "What?", "Amazing!", "No good.", "..."]
    assert not deslocadas(ja, en) and deslocadas(ja, ["Zzz..."] + en[:-1])
    assert codigos("{RED}あ{N}い{W} %d") == ["%d", "{RED}", "{W}"]
    assert confere_ingles("{K}はい、兄さん", "{K}Yes, brother.") == ([], [])
    assert len(confere_ingles("{K}はい", "Yes")[0]) == 1
    assert confere_ingles("兄", "Rolf-san, wait!")[0] and confere_ingles("色", "Such colour.")[0] and confere_ingles("あ", "ｱ")[0]
    assert tem("ルカ", "そのルカが") and not tem("ルカ", "イルカだ") and tem("白き魔女", "あの白き魔女の")
    assert confere_ingles("あ", "one two three", (5, 2))[1] and not confere_ingles("あ", "one two", (7, 1))[1]
    p = pathlib.Path(tempfile.mkdtemp()) / "t.tsv"; p.write_text("a\tNo.. I...... see...\nexe_b\t ..\\x \n", "utf-8")
    assert tsv(p) == ({"a": "No... I... see...", "exe_b": " ..\\x "}, []); shutil.rmtree(p.parent)
    assert confere_ingles("あ", "Who on earth?")[1] and not confere_ingles("あ", "I think that is it.")[1]
    assert solta("[HP] [2回]", "[HP] [Twice]") == "[HP] [Twice ]"
    assert confere_ingles("あ{X0D}", "one two{P}three{N}", (7, 1)) == ([], [])
    assert abre({"source": "{M0}[マイル]{M1}{N} 行こう。", "speaker": "マイル"}) == ("{M0}", "マイル", "{M1}{N}", "行こう。")
    J = object.__new__(Jogo); J.lim = {"item": [20, 1], "item_descricao": [39, 1]}
    J.cenas = {"c": [{"id": str(k), "source": "" if k == 5 else "あ。"} for k in range(42)]}
    assert [len(L) for _, L in partes(J, "c")] == [40, 1]
    lim = lambda n: J.limite({"notes": n})
    assert lim("cat=item | nome") == [20, 1] and lim("cat=item | descrição") == [39, 1] and lim("cat=nome | max_bytes=10") == [10, 1] and lim("cat=item | max_bytes=9") == [9, 1]
    assert abre({"source": "[ルカ]を追え", "speaker": "マイル"})[3] == "[ルカ]を追え"
    z = "{C14}Clanca{N}{C13}East: Pinsel, 268 milo{N}East: Fagott, 580 milo"
    assert placa("{C14}クランカ{N}{C13}東　ピンゼル　　268 ミロ{N}　　ファゴット　580 ミロ", "{C14}Clanca{N}{C13}East  Pinsel  268 milo{N}Fagott  580 milo") == z
    assert placa("東　あ　1 ミロ", z) == z and placa("あと985ミロ。", "Another 985 milo.") == "Another 985 milo."
    from syntactic_wrap import classify_eol_token, has_orphan_eol, syntactic_wrap_words
    assert classify_eol_token("the") == "func" and classify_eol_token('"The') == "func" and classify_eol_token("{C13}of") == "func"
    assert classify_eol_token("Mr.") == "prefix" and classify_eol_token("Lord") == "prefix"
    assert classify_eol_token("Lord,") == "" and classify_eol_token("in.") == "" and classify_eol_token('"the"') == ""
    g_ln = ["We traveled across the", "wide ocean."]
    dp_ln = syntactic_wrap_words("We traveled across the wide ocean.".split(" "), 24, 24, len, g_ln)
    assert dp_ln == ["We traveled across", "the wide ocean."] and not has_orphan_eol(dp_ln)
    g_tight = ["12345678901234567890 the", "123456789012345678901234"]
    assert syntactic_wrap_words(" ".join(g_tight).split(" "), 24, 24, len, g_tight) == g_tight
    s_oh = "Oh, but before that, Julio, listen to me a minute."
    dp_oh = syntactic_wrap_words(s_oh.split(" "), 48, 48, len, ["Oh, but before that, Julio, listen to me a", "minute."])
    assert dp_oh == ["Oh, but before that, Julio, listen to me", "a minute."] and not has_orphan_eol(dp_oh)
    s_well = "Well, of course I am. It's been ages since it was just you and me, Forty, going all the way to Clanca."
    g_well = ["Well, of course I am. It's been ages since it", "was just you and me, Forty, going all the way to", "Clanca."]
    dp_well = syntactic_wrap_words(s_well.split(" "), 48, 48, len, g_well)
    assert dp_well[0] == g_well[0] and all(len(ln.split()) > 1 and len(ln) > 12 for ln in dp_well[:-1]) and not has_orphan_eol(dp_well)
    print("ok")


if __name__ == "__main__":
    a = sys.argv[1:] or [""]
    if a[0] == "prepara": prepara(a[1], *map(int, a[2:]))
    elif a[0] == "confere":
        *_, e, av = confere(*a[1:4])
        print("\n".join(e[:60]) or "OK", f"\n{len(e)} erros, {len(av)} avisos"); print("\n".join(av[:15]))
        sys.exit(bool(e))
    elif a[0] == "envia":
        trava = LOTES / ".gravando"  # um agente por vez: o banco da série é aberto por todos os jogos
        for _ in range(300):
            try: os.close(os.open(trava, os.O_CREAT | os.O_EXCL)); break
            except FileExistsError: time.sleep(1)
        else: sys.exit(f"{trava} presa há 5 min: outro envio travou; avisar a sessão principal")
        try: envia(*a[1:4])
        finally: trava.unlink()
    elif a[0] == "aplica": aplica(*a[1:3])
    elif a[0] == "estado": estado()
    elif a[0] == "repete": repete(a[1])
    elif a[0] == "iguala": iguala(*a[1:])
    elif a[0] == "teste": teste()
    else: sys.exit(__doc__)
