"""Extrai o texto do ED5: python -X utf8 -I tools/ed5/extract.py
Grava traducao/ed5/extracted/scenes/<cena>.json e manifest.json. Formato em docs/PEDIDO_EXTRACAO.md, descobertas em docs/formatos/ed5.md.
"""
import json
import re
import struct
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from game import CFG, ROOT, XP, Exe, campo, load_all, pages, show  # noqa: E402

OUT = ROOT / "traducao" / "ed5" / "extracted"
MAX = 40
BIN = {0x62: "==", 0x63: "!=", 0x64: "<", 0x65: ">", 0x67: "e", 0x68: "&", 0x69: "|", 0x6A: "+", 0x6B: "-", 0x6D: "^", 0x6E: "*", 0x6F: "/", 0x70: "%"}
TALK = {"dialogo", "cutscene"}  # só estes repetem linha igual
FACES = 0x4B3610  # exe: ponteiros dos nomes fixos do comando 13


def expr(d, p):
    """Conta do roteiro (pilha) -> texto curto. V[n] = memória, F[n] = marca da história."""
    st = []
    while True:
        c = d[p]
        if c >= 0xC0:
            st.append(str(struct.unpack_from("<H", d, p + 1)[0]))
        elif c >= 0x80:
            st.append(f"V[{(d[p + 1] & 0x7F) << 8 | d[p + 2]:x}]")
        elif c < 0x60:
            st.append(str(c))
        elif c == 0x61:
            st.append(f"F[{st.pop()}]")
        elif c in (0x66, 0x6C):
            st.append(("não " if c == 0x66 else "-") + st.pop())
        elif c in BIN and len(st) > 1:
            b, a = st.pop(), st.pop()
            st.append(f"({a} {BIN[c]} {b})")
        elif c == 0x7B and d[p + 1] in (0x0A, 0x0B):
            n = struct.unpack_from("<H", d, p + 3)[0] if d[p + 2] >= 0xC0 else d[p + 2]
            st.append(f"primeira vez (F[{n}])" if d[p + 1] == 0x0B else f"desliga F[{n}]")
            p += 4 if d[p + 2] >= 0xC0 else 2
        else:
            return " ".join(st) or "conta não lida"
        p += 3 if c & 0x80 else 1


def speakers(objs, order, names, faces, reach):
    """Segue o fluxo -> {(entrada, posição do comando): [quem pode estar na caixa]}, "" = caixa sem nome.
    Bit 2 de 0x6B9898: ligam 12, 13 e 15; apagam 10, 2B e o código 04. Sub-rotina usa a mesma janela: herda o nome e devolve o que deixou."""
    who, memo = defaultdict(list), {}

    def run(m, i, start, name):
        """Rotina da entrada i, chamada do mapa m com esse nome na caixa -> nomes possíveis na volta."""
        key = (m, i, start, name)
        if key in memo:
            return memo[key]
        memo[key] = []  # laço de chamadas: a volta de dentro não acrescenta nome
        s, todo, seen, back = objs["ED5_DT00", i], [(start, name)], set(), []
        d = s.d
        while todo:
            p, n = todo.pop()
            if (p, n) in seen or p not in s.ops:
                continue
            seen.add((p, n))
            op, end = s.ops[p], s.ends[p]
            if n not in who[i, p]:
                who[i, p].append(n)
            nexts = [n]
            if op == 0x12:
                nexts = [names[m][d[p + 1]].replace("DUMMY", "") if m in names and d[p + 1] < len(names[m]) else ""]
            elif op == 0x13:
                nexts = [faces[d[p + 1]]]
            elif op == 0x15:
                nexts = [show(d[p + 1:s.texts[p + 1].end])]
            elif op in (0x10, 0x2B) or op == 0x0F and "{NEW}" in show(d[p + 1:s.texts[p + 1].end]):
                nexts = [""]
            elif op in (7, 0x0E, 0x21) and s.refs[p + 1]:
                nexts = run(m, i, s.refs[p + 1], n) or [n]
            elif op == 0x5F and ("ED5_DT00", s.u16(p + 1)) in objs:
                nexts = run(m, s.u16(p + 1), 0, n) or [n]
            if op == 0:
                back += [n] if n not in back else []
                continue
            jumps = [s.refs[q] for q in range(p + 1, end) if q in s.refs] if op in (1, 2, 3) else []
            todo += [(t, n) for t in reversed(jumps)]
            if op not in (2, 3):
                todo += [(end, x) for x in reversed(nexts)]
        memo[key] = back
        return back

    entries = sorted((i for pack, i in objs if pack == "ED5_DT00"), key=lambda i: (order.get(i, (99,)), i))
    for i in entries:
        if i in names:
            for a in map_roots(objs["ED5_DT00", i], str):
                run(i, i, a, "")
    for i in entries:  # o que ninguém chama
        for p in sorted(objs["ED5_DT00", i].ops):
            if (i, p) not in who:
                for m in sorted(reach(i)) or [i]:
                    run(m, i, p, "")
    return who


def walk(s, names, roots):
    """Textos de uma entrada de roteiro, em ordem de endereço: dicts com pos, op, comando, condição e começo de trecho."""
    d, out = s.d, []
    guards, label, cut = [], None, True
    owner = {}
    for a, t in roots.items():  # de que rotina é cada comando: quem chega primeiro, na ordem de map_roots
        todo = [a]
        while todo:
            p = todo.pop()
            while p in s.ops and p not in owner:
                owner[p] = t
                todo += [s.refs[q] for q in range(p + 1, s.ends[p]) if q in s.refs and s.ops[p] < 0x90]
                if s.ops[p] in (0, 2, 3):
                    break
                p = s.ends[p]
    marks = {}
    order = sorted(s.ops)
    texts = sorted(s.texts)
    k = 0
    for i, p in enumerate(order):
        op, nxt = s.ops[p], s.ends[p]
        guards = [g for g in guards if g[0] > p]
        if p in roots:
            cut, label = True, None
        if p in marks:
            label = marks[p]
        while k < len(texts) and texts[k] < nxt:
            t = s.texts[texts[k]]
            k += 1
            if t.pos <= p or t.op not in (0x0F, 0x15, 0x3B, 0x6F, 0x85):
                continue
            out.append({"pos": t.pos, "op": t.op, "at": p, "cut": cut, "root": owner.get(p), "soft": op == 0x0F and i and s.ops[order[i - 1]] in (0x10, 0x0C, 0x14),
                        "cond": " e ".join([*([label] if label else []), *(g[1] for g in guards)][-3:]), "live": t.pos in s.live})
            cut = False
        targets = [s.refs[q] for q in range(p + 1, nxt) if q in s.refs]
        if op == 1 and targets and targets[0] > p:
            guards.append((targets[0], expr(d, p + 1)))
        elif op == 3:
            e, q = expr(d, p + 1), min(q for q in s.refs if q > p)
            for w in range(q, nxt - 2, 4):
                v, t = struct.unpack_from("<H", d, w - 2)[0], s.refs[w]
                marks[t] = f"{marks[t]} ou {v}" if t in marks else f"{e} = {v}"
            marks.setdefault(s.refs[nxt - 2], f"{e} = outro")
        if op in (0, 2, 3):
            label, cut = None, True
    return out


def map_roots(s, name):
    """Onde cada rotina começa e de quem é."""
    n, r = s.u16(0x12), {}
    for i in range(n):
        r.setdefault(s.u16(s.u16(0x16) + 2 * i), f"conversa com {name(i) or f'personagem {i}'}")
    for j in range(s.u16(0x1A)):
        r.setdefault(s.u16(s.u16(0x18) + 18 * j + 16), f"gatilho {j}")
    for o, t in ((6, "evento ao entrar"), (0xA, "início"), (0xC, "rotina 0C"), (0xE, "rotina 0E")):
        r.setdefault(s.u16(o), t)
    for i in range(n):
        r.setdefault(s.u16(s.u16(0x14) + 2 * i), f"movimento de {name(i) or f'personagem {i}'}")
    return r


def chapters(objs):
    """Ordem da história: o menu de teste do mapa 152 lista os eventos por capítulo; os outros mapas seguem o vizinho mais perto (troca de mapa, comando 14)."""
    s = objs["ED5_DT00", 152]
    menus = [p for p in sorted(s.ops) if s.ops[p] == 0x85][1:]
    order = {}
    for ch, (a, b) in enumerate(zip(menus, [*menus[1:], len(s.d)])):
        for p in sorted(q for q in s.ops if a < q < b and s.ops[q] == 0x14):
            order.setdefault(s.u16(p + 2), (ch, len(order), 0))
    near = defaultdict(set)
    for (pack, i), x in objs.items():
        if pack == "ED5_DT00" and i != 152:
            for p, op in x.ops.items():
                if op in (0x14, 0x5F):
                    j = x.u16(p + 2) if op == 0x14 else x.u16(p + 1)
                    near[i].add(j)
                    near[j].add(i)
    front = sorted(order, key=order.get)
    while front:
        nxt = []
        for i in front:
            for j in sorted(near[i] - order.keys()):
                if ("ED5_DT00", j) in objs:
                    order[j] = (*order[i][:2], order[i][2] + 1)
                    nxt.append(j)
        front = nxt
    return order


def split(rows):
    """Cenas de até 40 linhas: corta em começo de rotina; rotina maior que isso, onde a janela fecha."""
    segs = []
    for r in rows:
        if r["cut"] or not segs:
            segs.append([])
        segs[-1].append(r)
    fine = []
    for g in segs:
        while len(g) > MAX:
            at = max((i for i in range(MAX // 2, MAX + 1) if g[i]["soft"]), default=MAX)
            fine.append(g[:at])
            g = g[at:]
        fine.append(g)
    scenes = []
    for g in fine:
        if not scenes or len(scenes[-1]) + len(g) > MAX or (len(scenes[-1]) >= MAX // 2 and g[0]["root"] != scenes[-1][-1]["root"]):
            scenes.append([])
        scenes[-1] += g
    return scenes


# exe: (até onde, categoria, nota). Endereço virtual do texto.
XP_CAT = ((0x4B1338, "sistema", "erro do motor"), (0x4B1B74, "batalha", "aviso de batalha"), (0x4B2BD8, "batalha", "menu de batalha"), (0x4B2F78, "sistema", "erro do motor"),
          (0x4B3324, "ui", "menu ou configuração"), (0x4BC7B0, "habilidade", "nome de magia ou técnica; original completa 20 bytes com espaço"),
          (0x4BE400, "item", "nome de item"), (0x4BE4F0, "nome", "nome fixo, comando 13"), (0x4BEA70, "sistema", "erro do motor"), (0x4BECD0, "ui", "janela de estado"),
          (0x4BEE5C, "sistema", "registro de memória"), (0x4BF2B8, "sistema", "janela do Windows, erro ou fonte"), (0x4BF2C4, "ui", "símbolo de elemento; o motor copia só 2 bytes"),
          (0x4BF33C, "sistema", "erro do motor"), (0x4BF388, "ui", "menu do título"), (0x4BF808, "ui", "menu do jogo"), (0x4BF9DC, "sistema", "menu de teste"), (0x4BFCCC, "ui", "menu do jogo"),
          (0x4BFE70, "sistema", "registro"), (0x4C0018, "ui", "moeda no texto, etiquetas {RIL} e {GENT}"), (0x4C01F0, "sistema", "erro do motor"),
          (0x4C0500, "ui", "aviso do jogo"), (0x4C0538, "sistema", "erro do motor"), (0x4C0944, "ui", "loja e inventário"), (0x4C2000, "sistema", "registro de teste"))
SKIP_XP = (0x4BF118, 0x4BF124)  # nomes das fontes do Windows: não traduzir


def main():
    objs, _ = load_all()
    xp = objs[XP, None]
    read = lambda s, p: s.text(p) if isinstance(s, Exe) else s.d[p:s.texts[p].end]
    faces = []
    for i in range(22):
        va = struct.unpack_from("<I", xp.d, FACES - Exe.BASE + 4 * i)[0] - Exe.BASE
        faces.append(show(xp.d[va:xp.d.index(0, va)]))
    order = chapters(objs)
    lines, left = [], []  # cena, texto, quem, notas, cat, lugares
    seen = {}

    def add(scene, key, p, page, text, cat, note, who=None, limit=None, box=None):
        if text.isascii() and not (cat in TALK and text):
            if text:
                left.append([*key, p, page, text])
            return
        place = [key[0], key[1], p, page]
        if cat not in TALK and (cat, text) in seen:
            row = seen[cat, text]
            row["at"].append(place)
            row["limit"] = min(filter(None, (row["limit"], limit)), default=None)
            row["box"] = min(filter(None, (row["box"], box)), default=None)
            return
        row = {"scene": scene, "source": text, "speaker": who, "cat": cat, "note": note, "limit": limit, "box": box, "at": [place]}
        lines.append(row)
        if cat not in TALK:
            seen[cat, text] = row

    # nomes primeiro: tabela dos mapas, comando 15 e inimigos
    uses = defaultdict(set)  # biblioteca -> mapas que a chamam
    for (pack, i), s in objs.items():
        if pack == "ED5_DT00":
            for p, op in s.ops.items():
                if op == 0x5F:
                    uses[s.u16(p + 1)].add(i)
    names = {}
    for (pack, i), s in objs.items():
        if pack == "ED5_DT00" and s.kind == "mapa":
            names[i] = [show(read(s, p)) for p in sorted(p for p, t in s.texts.items() if t.op == 0x12)][1:]
    for (pack, i), s in objs.items():
        if pack in ("ED5_DT00", "ED5_DT03"):
            for p, t in sorted(s.texts.items()):
                if t.op in (0x12, 0x15, 0x90, 0x94):
                    enemy = t.op >= 0x90
                    add("a_inimigos" if enemy else "a_nomes", (pack, i), p, 0, show(read(s, p)), "monstro" if enemy else "nome",
                        "nome do grupo inimigo no aviso de batalha" if enemy else "nome na caixa de fala", None, 14 if enemy else 45)

    def namer(i):
        def one(n):
            got = {names[j][n] for j in reach(i) if n < len(names[j])} - {"DUMMY", ""}
            return " / ".join(sorted(got)) or None
        return one

    def reach(i, done=()):
        """Mapas em que o texto da entrada pode aparecer: ela mesma, ou quem chama a biblioteca."""
        if i in names:
            return {i}
        return {m for j in uses[i] if j not in done for m in reach(j, (*done, i))}

    single = Counter()
    for (pack, i), s in objs.items():
        if pack == "ED5_DT00":
            for p, t in s.texts.items():
                if t.op == 0x0F:
                    single[read(s, p)] += 1
    flow = speakers(objs, order, names, faces, reach)
    last = (len(set(c for c, *_ in order.values())), 0, 0)
    for i in sorted((i for pack, i in objs if pack == "ED5_DT00"), key=lambda i: (order.get(i, last), i)):
        s, name = objs["ED5_DT00", i], namer(i)
        rows = walk(s, name, map_roots(s, name) if s.kind == "mapa" else {0: "biblioteca"})
        rows = [{**r, "page": g, "pages": len(ps), "raw": b, "kata": kata, "cut": r["cut"] and not g, "soft": r["soft"] and not g}
                for r in rows if r["op"] != 0x15 for ps in [pages(read(s, r["pos"]))] for g, (b, kata) in enumerate(ps)]
        for r in rows:  # {NEW} refaz a caixa sem a linha do nome, até o próximo comando de nome
            bare = r["op"] != 0x0F or (r["page"] and bare) or "{NEW}" in show(r["raw"], r["kata"])
            r["said"] = [] if bare else [x for x in flow[i, r["at"]] if x]
            text = show(r["raw"], r["kata"])
            told = r["op"] == 0x0F and ((r["page"] and told) or text.startswith(("{C13}", "{C14}")) and "うわーっ" not in text)  # cor de narração, menos um grito do フォルト
            r["who"] = r["said"][0] if r["said"] and not told else None
            r["left"] = r["said"][0] if r["said"] and told else None
        ch = order.get(i, last)[0]
        for n, group in enumerate(split(rows), 1):
            scene = f"c{ch}_m{i:03}_{n:02}"
            for r in group:
                p, op, n_uses = r["pos"], r["op"], single[read(s, r["pos"])]
                cat = "ui" if op in (0x3B, 0x85) else "cutscene" if op == 0x6F else "dialogo" if r["who"] else "sistema" if n_uses > 2 and not r["left"] else "cutscene"
                kind = {0x3B: "opção de escolha", 0x85: "opção de escolha, lista longa", 0x6F: "legenda na tela"}.get(op, "" if r["who"] else "sem nome: narração, placa ou aviso")
                where = r["root"] if s.kind == "mapa" else "biblioteca usada em " + ",".join(f"{m:03}" for m in sorted(reach(i))[:8])
                note = " | ".join(filter(None, (kind, where, f"se {r['cond']}" if r["cond"] else "", "" if r["live"] else "sem uso achado",
                                                "falante incerto: " + "/".join(r["said"]) if r["said"][1:] else "",
                                                f"a caixa mostra o nome {r['left']}" if r["left"] else "",
                                                f"página {r['page'] + 1} de {r['pages']}" if r["pages"] > 1 else "")))
                add(scene, ("ED5_DT00", i), p, r["page"], show(r["raw"], r["kata"]), cat, note, r["who"], 99 if op != 0x0F else None, {0x3B: (66, "escolha"), 0x85: (66, "escolha"), 0x6F: (48, "legenda")}.get(op))

    for i, scene, cat, note in ((0, "s_lugares", "mapa", "nome do lugar ao chegar"), (7, "s_lojas", "dialogo", ""), (8, "s_magias", "habilidade", "descrição"),
                                (15, "s_livro", "livro", ""), (30, "s_monstros", "monstro", "caderno de monstros; campo fixo")):
        s = objs["ED5_DT09", i]
        for p in sorted(s.texts, key=s.index.get):
            n, b = s.index[p], read(s, p)
            ps = pages(b)
            item = i == 7 and n >= 50
            who = m[1] if i == 7 and not item and (m := re.match(r"\{C14\}(.+?)\{N\}", show(b))) else None
            for g, (page, kata) in enumerate(ps):
                nt = (f"descrição do item {n - 50}" if item else f"loja, linha {n}" if i == 7 else f"livro {n}, página {g + 1} de {len(ps)}" if i == 15 else f"{note}, número {n}")
                add(f"s_itens_{(n - 50) // 40:02}" if item else f"s_livro_{n:02}" if i == 15 else scene, ("ED5_DT09", i), p, g, show(page, kata), "item" if item else cat, nt, who, campo("ED5_DT09", i, 0, n)[2], (48, "loja") if i == 7 and not item else None)

    for name in (XP, CFG):
        s = objs[name, None]
        for p in sorted({*s.texts, *(a - Exe.BASE for a in s.FAKE if name == XP)}):
            va, box = p + Exe.BASE, s.box(p)
            if name == XP and va in s.FAKE:  # não é texto, mas segura o número: os lotes já estão cortados
                lines.append({"scene": f"x_exe_{next(c for hi, c, t in XP_CAT if va < hi)}", "cat": None})
                continue
            if name == XP and va in SKIP_XP:
                left.append([name, None, p, 0, show(read(s, p))])
                continue
            cat, note = next((c, t) for hi, c, t in XP_CAT if va < hi) if name == XP else ("ui", "configurador")
            add(f"x_{'exe' if name == XP else 'cfg'}_{cat}", (name, None), p, 0, s.show(p), cat, f"{note} | {va:06x}" + (f" | janela de {box[0]} letras" if box and "%" in s.show(p) else ""), None,
                s.ROOM.get(va) if name == XP else None, (box[0], f"t{box[0]:02}x{box[1]}") if box and "%" not in s.show(p) else None)

    # numeração, depois de juntar os iguais; cena grande que não é roteiro também vira blocos de 40
    count, manifest, scenes = Counter(), {}, defaultdict(list)
    for r in lines:
        count[r["scene"]] += 1
        name, n = r["scene"], count[r["scene"]]
        if name[0] != "c":
            name = f"{name}_{(n - 1) // MAX + 1:02}"
            n = (n - 1) % MAX + 1
        if not r["cat"]:
            continue
        pack, entry, p, page = r["at"][0]
        id_ = f"{name}_{n:03}"
        row = {"id": id_, "source": r["source"]}
        if r["speaker"]:
            row["speaker"] = r["speaker"]
        more = f" | igual em mais {len(r['at']) - 1}" if len(r["at"]) > 1 else ""
        row["notes"] = f"file={pack}{'' if entry is None else f'/{entry:04}'}@{p:04x} | cat={r['cat']} | max_bytes={r['limit'] or 'livre'}" + (f" | caixa={r['box'][1]}" if r["box"] else "") + (f" | {r['note']}" if r["note"] else "") + more
        scenes[name].append(row)
        manifest[id_] = r["at"]
    (OUT / "scenes").mkdir(parents=True, exist_ok=True)
    for f in (OUT / "scenes").glob("*.json"):  # restos de uma extração anterior com outros nomes
        f.unlink()
    for name, rows in scenes.items():
        (OUT / "scenes" / f"{name}.json").write_text(json.dumps(rows, ensure_ascii=False, indent=1), encoding="utf-8")
    lines = [r for r in lines if r["cat"]]
    cats = Counter(r["cat"] for r in lines)
    (OUT / "manifest.json").write_text(json.dumps({"lugares": "id -> [arquivo, entrada, posição, página]", "cenas": sorted(scenes), "categorias": cats, "fora": left, "ids": manifest},
                                                  ensure_ascii=False), encoding="utf-8")
    print(len(scenes), "cenas,", len(lines), "linhas,", sum(len(r["at"]) for r in lines), "lugares;", dict(cats), "; fora (só ASCII):", len(left))


if __name__ == "__main__":
    main()
