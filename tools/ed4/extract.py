"""Extrai os textos do ED4: work/game/ed4 -> traducao/ed4/extracted/scenes/*.json e manifest.json.
Uso: python -X utf8 -I tools/ed4/extract.py
"""
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "ed4")]
import lbdat  # noqa: E402
from script import ARGS, OPS, STOPS, Ins, header, linear, u16  # noqa: E402

GAME = ROOT / "work" / "game" / "ed4"
OUT = ROOT / "traducao" / "ed4" / "extracted"
MAX = 40
TAGS = {1: "{N}", 4: "{P}", 5: "{G}", 6: "{NUM}", 8: "{QUEM}", 9: "{MAGIA}"}
BACK = {v: bytes([k]) for k, v in TAGS.items()}
JP = re.compile("[\u3005-\u3007\u3041-\u30ff\u4e00-\u9fff\uff01-\uff5e]")

# tabelas do SYSTEM e do BATTLE: (arquivo, entrada) -> (início, passo, quantos, {ponteiro: categoria}, nome da cena)
TABLES = {
    ("SYSTEM.DAT", 32): (0, 28, 173, {24: "item", 26: "item"}, "itens_importantes"),
    ("SYSTEM.DAT", 33): (0, 46, 274, {42: "habilidade", 44: "habilidade"}, "magias"),
    ("SYSTEM.DAT", 34): (0, 24, 85, {22: "mapa"}, "lugares"),
    ("SYSTEM.DAT", 43): (2, 34, 336, {30: "item", 32: "item"}, "itens"),
    ("BATTLE.DAT", 366): (0, 54, 6, {50: "batalha", 52: "batalha"}, "taticas"),
}
# nomes de tamanho fixo: (posição, passo, bytes do campo)
PLACE_NAME = (6, 24, 16)
FIGHTER_NAME = (0x19C, 18)
PARTY = (3, 868)  # entrada 3: 14 pessoas, cada uma com 2 fichas de 430 bytes e mais 8; inimigo: uma ficha por entrada
EXES = ["ED4_XP.EXE", "ED4_ENV.EXE", "DLLDV/DXWDEV.DLL", "DLLDV/MIDIDEV.DLL"]
NOT_TEXT = {"ＭＳ 明朝", "(甅"}
ONE = "無他状癒強弱水風土火本"  # textos de um ideograma só que são texto mesmo (o resto é ponteiro lido como texto)


def tag(b):
    """Bytes do jogo -> texto com etiquetas."""
    out, p, run = [], 0, 0
    while p < len(b):
        c = b[p]
        if c >= 32 or c in (9, 10, 13) and c not in TAGS:
            p += 2 if 0x81 <= c <= 0x9F or 0xE0 <= c <= 0xFC else 1
            continue
        out.append(b[run:p].decode("cp932"))
        if c in (2, 3):
            out.append(f"{{{'C' if c == 2 else 'K'}{b[p + 1]}}}")
            p += 2
        elif c == 7:
            out.append(f"{{ITEM{u16(b, p + 1)}}}")
            p += 3
        elif c in TAGS:
            out.append(TAGS[c])
            p += 1
        else:
            raise ValueError(f"código {c:02x} sem etiqueta: {b!r}")
        run = p
    return "".join(out) + b[run:].decode("cp932")


def untag(s):
    """Texto com etiquetas -> bytes do jogo."""
    out = bytearray()
    for x in re.split(r"(\{[^}]*\})", s):
        if x in BACK:
            out += BACK[x]
        elif m := re.fullmatch(r"\{([CK]|ITEM)(\d+)\}", x):
            n = int(m[2])
            out += b"\7" + struct.pack("<H", n) if m[1] == "ITEM" else bytes([2 if m[1] == "C" else 3, n])
        elif x.startswith("{"):
            raise ValueError(f"etiqueta desconhecida {x}")
        else:
            out += x.encode("cp932")
    return bytes(out)


def cstr(d, p):
    return d[p:d.index(0, p)]


def rich(d, p):
    """Texto de tabela até o NUL: a cor 0 ({C0}) põe um byte 0 que não é o fim."""
    q = p
    while d[q]:
        q += {2: 2, 3: 2, 7: 3}.get(d[q], 1)
    return d[p:q]


def plain(s):
    return re.sub(r"\{[^}]*\}", "", s).strip()


def show(args):
    """Expressão do roteiro -> texto curto para as notas."""
    st, i = [], 0
    while i < len(args):
        a = args[i]
        i += 1
        if isinstance(a, str) and re.fullmatch("c[0-9a-f]{2}", a):
            n = len(ARGS[int(a[1:], 16)].replace("E", ""))
            st.append(f"{a}[{','.join(map(str, args[i:i + n]))}]")
            i += n
        elif a in ("!", "neg", "~"):
            st.append(f"{a}{st.pop()}")
        elif isinstance(a, str) and a in OPS.values():
            b = st.pop()
            st.append(f"({st.pop()}{a}{b})")
        else:
            st.append(str(a))
    return " ".join(st)


class Book:
    """Junta linhas; texto idêntico fora de diálogo vira uma linha só com vários lugares."""

    def __init__(self):
        self.scenes, self.places, self.once = {}, {}, {}

    def add(self, scene, b, place, cat, note, speaker="", limit=0, once=True):
        s = tag(b)
        if untag(s) != b:
            raise ValueError(f"texto não volta igual: {b!r}")
        key = (cat, limit, s)
        if once and key in self.once:
            self.places[self.once[key]].append(place)
            return
        rows = self.scenes.setdefault(scene, [])
        i = f"{scene}_{len(rows) + 1:03}"
        file = place[0] + (f"#{place[1]:04}" if isinstance(place[1], int) and place[0].endswith("DAT") else "")
        notes = [f"file={file}", f"cat={cat}", f"max_bytes={limit or 'livre'}", note]
        rows.append({"id": i, "source": s, "speaker": speaker, "notes": " | ".join(x for x in notes if x)})
        self.places[i] = [place]
        if once:
            self.once[key] = i


def group(code):
    """Ordem da história pelo código do mapa (critério em docs/formatos/ed4.md)."""
    kind, last = code[:2], code[6:7]
    return {"OP": 0, "EP": 3, "TS": 9, "VS": 9}.get(kind, 2 if last == "5" else 1)


def speakers(d, starts, stop):
    """Segue o fluxo do roteiro -> {posição: [quem pode estar falando ali]}; o nome vale só dentro do seu ramo."""
    who, ins, todo = {}, {}, [(t, "") for t in sorted(starts, reverse=True)]
    while todo:
        p, name = todo.pop()
        if not 0 < p < stop or name in who.setdefault(p, []):
            continue
        who[p].append(name)
        i = ins[p] = ins.get(p) or Ins(d, p)
        if i.op in (0x42, 0x43, 0x45):
            name = ""
        elif i.op == 0x49:
            name = plain(tag(d[slice(*i.texts[0])]))
        # 16, 57, 58 e 89 registram outro roteiro: ele começa sem nome
        todo += [(t, "" if i.op in (0x16, 0x57, 0x58, 0x89) else name) for _, t in reversed(i.refs) if t]
        if i.op not in STOPS:
            todo.append((i.end, name))
    return who


def talk(book, file, entry, d, code, begin, labels, stop, names, cat):
    """Roteiro inteiro -> cenas de até 40 linhas, cortadas em troca de evento ou fim de conversa."""
    rows, speaker, label, ifs, cases, case, brk = [], "", "", [], {}, "", True
    flow = speakers(d, labels, stop)
    for i in linear(d, begin, stop):
        if i.at in labels:
            label, brk, speaker = labels[i.at], True, ""
        if i.at in cases:
            case = cases[i.at]
        ifs = [x for x in ifs if x[0] > i.at]
        if i.op == 0x01 and i.refs[-1][1] > i.at:
            ifs.append((i.refs[-1][1], show(i.args[1:-1])))
        elif i.op == 0x03:
            k = next(n for n, a in enumerate(i.args) if isinstance(a, str) and a.startswith("->"))
            head = show(i.args[1:k - 1])
            for (_, t), v in zip(i.refs[:-1], i.args[k - 1::2]):
                cases[t] = f"{head}={v}"
            cases[i.refs[-1][1]] = ""
        elif i.op in (0x42, 0x43, 0x45):
            speaker, brk = "", True
        elif i.op == 0x49:
            a, b = i.texts[0]
            speaker = plain(tag(d[a:b]))
            book.add("nomes", d[a:b], [file, entry, a], "nome", "nome de quem fala")
        said = [x for x in flow.get(i.at, [speaker]) if x] or [""]
        doubt = "falante incerto: " + "/".join(said) if i.op != 0x1E and (said[1:] or said[0] and i.at not in flow) else ""
        for n, (a, b) in enumerate(i.texts if i.op != 0x49 else []):
            what = {0x1E: f"opção {n + 1}/{len(i.texts)}", 0x74: "página de livro", 0x85: "uma vez por pessoa do grupo"}.get(i.op, "")
            cond = " e ".join(x[1] for x in ifs[-3:])
            note = "; ".join(x for x in (label, what, case and f"caso {case}", cond and f"se {cond}", doubt) if x)
            c = "livro" if i.op == 0x74 and cat == "livro" else "ui" if i.op == 0x1E else cat
            rows.append((brk, d[a:b], a, said[0] if i.op != 0x1E else "", note, c))
            brk = False
        if i.op in (0x00, 0x0A):
            brk = True
    part, n = 1, 0
    for k, (brk, b, a, who, note, c) in enumerate(rows):
        run = next((j for j in range(k + 1, len(rows)) if rows[j][0]), len(rows)) - k if brk else 0
        if n and (n + run > MAX or n == MAX):
            part, n = part + 1, 0
        book.add(f"{code}_{part:02}", b, [file, entry, a], c, note, who, once=False)
        n += 1


def scenario(book, entries):
    maps = {}
    for k, e in enumerate(entries):
        if e:
            d = lbdat.unpack(e)[0]
            maps[k] = (d, cstr(d, header(d)[2]).decode("ascii"))
    for k in sorted(maps, key=lambda k: (group(maps[k][1]), k)):
        d, code = maps[k]
        _, starts, end = header(d)
        names, p = [], end
        while p < len(d):
            names.append(cstr(d, p).decode("cp932"))
            p += len(cstr(d, p)) + 1
        for t, w in starts.items():
            if m := re.match(r"ator (\d+) ", w):
                n = int(m[1])
                starts[t] = w + (f" ({names[n]})" if n < len(names) else "")
        begin = min(starts)
        cat = "cutscene" if code[:2] in ("OP", "EV", "EP") else "dialogo"
        talk(book, "SCENARIO.DAT", k, d, f"{group(code)}_{k:03}_{code}", begin, starts, end, names, cat)


def tables(book, packs):
    for (file, entry), (base, step, count, cols, name) in TABLES.items():
        d = lbdat.unpack(packs[file][entry])[0]
        for r in range(count):
            title = ""
            if name == "lugares":
                p = base + r * step + PLACE_NAME[0]
                title = tag(cstr(d, p))
                if title:
                    book.add(name, cstr(d, p), [file, entry, p], "mapa", f"registro {r}, nome", limit=PLACE_NAME[2] - 1)
            for off, cat in cols.items():
                p = u16(d, base + r * step + off)
                b = rich(d, p)
                if off == min(cols) and name != "lugares":
                    title = tag(b)
                if b:
                    what = "nome" if off == min(cols) and name != "lugares" else f"descrição de {plain(title)}"
                    if name == "magias" and what == "nome" and not rich(d, u16(d, base + r * step + max(cols))).strip(b" \x81\x40"):
                        what += " | caixa=golpe"  # sem descrição nunca entra em lista: só aparece no letreiro da batalha
                    if name == "taticas":
                        what += f" | caixa=tatica{'_descricao' * (off != min(cols))}"
                    book.add(name, b, [file, entry, p], cat, f"registro {r}, {what}")
    pos, size = FIGHTER_NAME
    for entry, e in enumerate(packs["BATTLE.DAT"]):
        if not e or entry < 3:
            continue
        try:
            d = lbdat.unpack(e)[0]
        except (ValueError, IndexError, struct.error):
            continue  # entrada sem compressão (som PCM1)
        spots = [m + k + pos for m in range(0, len(d), PARTY[1]) for k in (0, 430)] if entry == PARTY[0] else [pos] if len(d) == 430 else []
        for p in spots:
            b = cstr(d, p)
            if entry == PARTY[0]:
                book.add("lutadores", b, ["BATTLE.DAT", entry, p], "nome", "personagem do grupo", limit=14)  # 14 letras não encostam no vizinho no painel de baixo
            elif JP.search(b.decode("cp932", "replace")):
                book.add("lutadores", b, ["BATTLE.DAT", entry, p], "monstro", "nome na batalha", limit=size - 1)


def exe_strings(d):
    """Textos japoneses de um executável que algum ponteiro de 32 bits usa -> {VA: (bytes, [posições dos ponteiros])}."""
    pe = u32(d, 60)
    base = u32(d, pe + 52)
    out = {}
    secs = {n: (va, raw, off) for n, va, raw, off in sections(d)}
    va, raw, off = secs[b".data"]
    for m in re.finditer(rb"[^\0]+(?=\0)", d[off:off + raw]):
        b = m[0]
        try:
            s = tag(b)
        except (ValueError, IndexError):
            continue
        t = plain(s)
        if not JP.search(t) or t in NOT_TEXT or len(JP.findall(t)) == 1 and len(t) < 3 and t not in ONE or re.search("[\uff61-\uff9f\ue000-\uf8ff]", t):
            continue
        addr = base + va + m.start()
        refs, q = [], -1
        while (q := d.find(struct.pack("<I", addr), q + 1)) >= 0:
            refs.append(q)
        if refs:
            out[addr] = (b, refs)
    return out


def u32(d, p):
    return struct.unpack_from("<I", d, p)[0]


def sections(d):
    pe = u32(d, 60)
    o = pe + 24 + u16(d, pe + 20)
    for i in range(u16(d, pe + 6)):
        s = o + 40 * i
        yield d[s:s + 8].rstrip(b"\0"), u32(d, s + 12), u32(d, s + 16), u32(d, s + 20)


def dialogs(d):
    """Janelas (RT_DIALOG) -> [(número, posição da entrada de dados, bytes)]."""
    va, _, off = {n: (va, raw, off) for n, va, raw, off in sections(d)}.get(b".rsrc", (0, 0, 0))

    def kids(o):
        n = u16(d, off + o + 12) + u16(d, off + o + 14)
        return [(u32(d, off + o + 16 + 8 * i), u32(d, off + o + 20 + 8 * i) & 0x7FFFFFFF) for i in range(n)]

    for kind, o in kids(0) if off else ():
        for num, o2 in kids(o) if kind == 5 else ():
            for _, leaf in kids(o2):
                p = u32(d, off + leaf) - va + off
                yield num, off + leaf, d[p:p + u32(d, off + leaf + 4)]


def dialog_texts(b):
    """DLGTEMPLATE ou DLGTEMPLATEEX -> [(início, fim, texto)] de títulos e controles, fora fonte e classe."""
    ex = u16(b, 2) == 0xFFFF
    out, p = [], 26 if ex else 18
    count = u16(b, 16 if ex else 8)

    def name(p, keep):
        if u16(b, p) == 0xFFFF:
            return p + 4
        q = p
        while u16(b, q):
            q += 2
        if keep and q > p:
            out.append((p, q, b[p:q].decode("utf-16-le")))
        return q + 2

    p = name(name(name(p, False), False), True)
    if u32(b, 12 if ex else 0) & 0x40:
        p = name(p + (6 if ex else 2), False)
    for _ in range(count):
        p = (p + 3 & ~3) + (24 if ex else 18)
        p = name(name(p, False), True)
        p += 2 + u16(b, p)
    return out


# textos do exe com espaço contado: tamanhos em traducao/ed4/limites.json, motivos em docs/formatos/ed4.md
EXE_BOX = {va: box for box, at in {
    "aviso_inimigo": [0x4D914C], "efeito_sem_poder": [0x4D91C8], "efeito": [0x4D91F8],
    "alvo": [0x4D923C, 0x4D9244, 0x4D924C, 0x4D9254, 0x4D9284, 0x4D928C],
    "elemento": range(0x4D925C, 0x4D9284, 4), "linha_vitoria": [0x4D9294, 0x4D92B4, 0x4D92FC],
    "titulo_vitoria": [0x4D92D4, 0x4D931C, 0x4D938C], "titulo_nivel": [0x4D9350],
    "moldura_lugar": [0x4DAA90], "dinheiro": [0x4DB52C],
    "rotulo": range(0x4DB48C, 0x4DB4CC, 8), "tipo_item": [0x4DAA00, 0x4DAA10, 0x4DAA18, 0x4DAA20, 0x4DAA2C, 0x4DAA30],
    "titulo_capitulo": [0x4DC5A8, 0x4DC5B4, 0x4DC5C0, 0x4DC5D4], "titulo_parte": [0x4DC5E4, 0x4DC5F0, 0x4DC5F8, 0x4DC600, 0x4DC608],
}.items() for va in at}


def executables(book):
    for f in EXES:
        d = (GAME / f).read_bytes()
        scene = "exe_" + Path(f).stem.lower()
        for va, (b, refs) in exe_strings(d).items():
            cat = "batalha" if f == EXES[0] and va < 0x4D93F8 else "sistema" if va >= 0x4DC620 or f != EXES[0] else "ui"
            box = EXE_BOX.get(va) if f == EXES[0] else "lista_som" if f == EXES[1] and va == 0x40A040 else None
            note = (f"caixa={box} | " if box else "") + f"va={va:#x}" + ("; manter os %c %s %d na mesma ordem" if b"%" in b else "")
            book.add(scene, b, [f, "exe", va], cat, note)
    f = EXES[1]
    for num, _, b in dialogs((GAME / f).read_bytes()):
        for n, (_, _, s) in enumerate(dialog_texts(b)):
            if JP.search(s) or re.search("[\uff66-\uff9f]", s):
                book.add("exe_ed4_env", s.encode("cp932"), [f, f"dlg{num}", n], "sistema", f"janela {num}, texto {n}; & marca a tecla de atalho")


def build():
    packs = {f: lbdat.read(GAME / "LIB" / f) for f in ("SCENARIO.DAT", "SYSTEM.DAT", "BATTLE.DAT")}
    book = Book()
    scenario(book, packs["SCENARIO.DAT"])
    d = lbdat.unpack(packs["SYSTEM.DAT"][36])[0]
    _, starts, end = header(d)
    talk(book, "SYSTEM.DAT", 36, d, "9_menu_teste", min(starts), starts, end, [], "sistema")
    d = lbdat.unpack(packs["SYSTEM.DAT"][40])[0]
    talk(book, "SYSTEM.DAT", 40, d, "livros", 0, {}, len(d), [], "livro")
    d = lbdat.unpack(packs["BATTLE.DAT"][361])[0]
    talk(book, "BATTLE.DAT", 361, d, "batalha_dica", 0, {}, len(d), [], "dialogo")
    tables(book, packs)
    executables(book)
    return book


if __name__ == "__main__":
    book = build()
    dst = OUT / "scenes"
    dst.mkdir(parents=True, exist_ok=True)
    for old in dst.glob("*.json"):
        old.unlink()
    for name, rows in book.scenes.items():
        (dst / f"{name}.json").write_text(json.dumps(rows, ensure_ascii=False, indent=1), "utf-8")
    files = ["LIB/SCENARIO.DAT", "LIB/SYSTEM.DAT", "LIB/BATTLE.DAT", *EXES]
    info = {f: {"size": (GAME / f).stat().st_size, "md5": hashlib.md5((GAME / f).read_bytes()).hexdigest()} for f in files}
    (OUT / "manifest.json").write_text(json.dumps({"encoding": "cp932", "files": info, "texts": book.places}, ensure_ascii=False), "utf-8")
    cats = {}
    for rows in book.scenes.values():
        for r in rows:
            c = re.search(r"cat=(\w+)", r["notes"])[1]
            n, k = cats.get(c, (0, 0))
            cats[c] = n + 1, k + len(plain(r["source"]))
    print(len(book.scenes), "cenas,", sum(map(len, book.scenes.values())), "linhas")
    print(*(f"{c}: {n} linhas, {k} letras" for c, (n, k) in sorted(cats.items())), sep="\n")
