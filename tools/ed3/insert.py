"""Grava traduções do ED3 numa pasta de saída; a cópia do jogo só é lida.
Uso: python -X utf8 -I tools/ed3/insert.py TEXTOS SAÍDA   TEXTOS = .json {id: texto} ou pasta com vários
     python -X utf8 -I tools/ed3/insert.py --check        provas: ida e volta igual, texto longo, quebra, página e imagens
Também grava os PNGs de traducao/ed3/imagens.
O texto chega corrido: aqui ele é quebrado entre palavras, e o que passa da caixa continua em outra página.
"""
import json
import re
import shutil
import struct
import sys
from functools import lru_cache
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import ed3fmt as F  # noqa: E402
import extract as X  # noqa: E402
import images  # noqa: E402
import imagens  # noqa: E402
from syntactic_wrap import syntactic_wrap_words  # noqa: E402

COLS = 48   # colunas de 8 px da caixa de fala
WIDE = {"ITEM": 16, "MAGIA": 16, "PRECO": 9, "MEIO_PRECO": 9, "NUM": 9}   # maior valor que o jogo põe no lugar da etiqueta
# mesma pessoa com o nome trocado no original (docs/ERROS_DO_ORIGINAL.md): errado -> certo
RENAME = {"トリタ村長": "トルタ村長"}
ONE_ENEMY = 0x452348   # "%c%sが現れた。", fora da extração: sai da tradução de 0x452358, "%s%c%sが現れた。"
# Área de roteiros na memória: endereço do número no executável, valor original, valor novo.
# Mapa 0x2000 -> 0x8000, batalha 0x800 -> 0x4000, 4 aliados 0x100 -> 0x400 cada, itens 0x1000 -> 0x3000.
GROW = [
    (0x41FEF9, 0x3AC6EE, 0x3AC6EE + 0xC400), (0x41FF12, 0x3AC6EE, 0x3AC6EE + 0xC400), (0x420021, 0x3C00, 0x10000),
    (0x438AFD, 0x2000, 0x8000), (0x438B42, 0x800, 0x4000), (0x438B54, 0x100, 0x400), (0x438B65, 0x200, 0x800),
    (0x438B6B, 0x300, 0xC00), (0x438B70, 0x400, 0x1000),
    # descrição na loja, na lista de magias e no uso do item: o inglês não cabe em 160 e 256 bytes
    (0x43D34B, 0xA0, 0x200), (0x43D6F9, 0xA0, 0x200), (0x43BA78, 0x100, 0x300), (0x43BA9D, 0x114, 0x314),
    (0x40C232, 0x186A036A, 0x1A6A036A), (0x40C23C, 0xA8, 0xA0),   # aviso de inimigo: 24 -> 26 colunas, 8 px à esquerda
]
ROOM = {"mapa": 0x8000, "batalha": 0x4000, "direto": 0x4000, "descricoes": 0x1000, "rotulos": 0x1000}


def room(fid, kind):
    return 0x3000 if fid == 0xC004 else 0x400 if 0xC006 <= fid < 0xC014 else ROOM[kind]


# Letras largas que não são texto em japonês, e por isso não estão nas tabelas: {endereço no arquivo: (antes, depois)}, no mesmo tamanho.
LATIN = {0x526E8: ("Ｂ Ｇ Ｍ", "BGM"), 0x5282C: ("ＯＦＦ", "OFF"), 0x52834: ("Ｏ  Ｎ", "ON"), 0x529F0: ("   Ｂ  Ｇ  Ｍ   ", "      BGM"), 0x56F10: ("ＨＰ", "HP"),
         **dict.fromkeys((0x56F44, 0x56F7C, 0x5700C, 0x57064), ("ＭＰ", "MP"))}


def patch_exe(b, edits):
    """edits: {endereço: bytes novos}. Os textos vão para uma seção nova e os ponteiros passam a apontar para ela."""
    b = bytearray(b)
    for a, old, new in GROW:
        if struct.unpack_from("<I", b, a - F.BASE)[0] != old:
            raise ValueError(f"executável diferente do esperado em {a:06X}")
        struct.pack_into("<I", b, a - F.BASE, new)
    if not edits:
        return bytes(b)
    for o, (old, new) in LATIN.items():
        old = old.encode("cp932")
        if b[o:o + len(old)] != old:
            raise ValueError(f"executável diferente do esperado em {o:06X}")
        b[o:o + len(old)] = new.encode().ljust(len(old))
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    n = struct.unpack_from("<H", b, pe + 6)[0]
    head = pe + 24 + struct.unpack_from("<H", b, pe + 20)[0] + 40 * n
    size = struct.unpack_from("<I", b, pe + 80)[0]
    if any(b[head:head + 40]) or len(b) % 0x1000 or size % 0x1000:
        raise ValueError("sem lugar para a seção nova")
    data = bytearray()
    strings = F.exe_strings(bytes(b))
    if 0x452358 in edits:
        t = edits[0x452358]
        edits = {**edits, ONE_ENEMY: t[t.rindex(b"%c"):]}
        strings.append((ONE_ENEMY, b"", [0x40C219]))
    for a, _, refs in strings:
        if a in F.FIXED and a in edits:
            b[a - F.BASE:a - F.BASE + F.FIXED[a]] = edits[a].ljust(F.FIXED[a], b"\0")
        elif a in edits:
            for r in refs:
                struct.pack_into("<I", b, r - F.BASE, F.BASE + size + len(data))
            data += edits[a] + b"\0"
    data += bytes(-len(data) % 0x1000)
    b[head:head + 40] = struct.pack("<8s6I2HI", b".texto", len(data), size, len(data), len(b), 0, 0, 0, 0, 0x40000040)
    struct.pack_into("<H", b, pe + 6, n + 1)
    struct.pack_into("<I", b, pe + 80, size + len(data))
    return bytes(b + data)


def carry(us, edits):
    """Página não traduzida depois de uma traduzida: repõe o modo hiragana/katakana que vinha da anterior."""
    touched, kata, last = False, False, None
    for u in us:
        if u.what != "fala" or last is None or u.start != last + 1:
            touched = kata = False
        if u.start in edits:
            touched = True
        elif touched:
            edits[u.start] = (u.end, (b"\xa2" if kata else b"\xa3") + u.raw)
        kata, last = F.to_text(u.raw, kata)[1], u.end


def width(t):
    """Colunas de 8 px que o texto ocupa. Única medida deste arquivo: letra proporcional na DLL muda aqui e em COLS."""
    return len(re.sub(r"\{(\w+)\}", lambda m: "0" * WIDE.get(m[1], 0), t).encode("cp932"))


def wrap(text, cols, rows, at=(0, 0), pages=False):
    """Quebra entre palavras e mantém os {N} do texto. at = (linhas cheias, coluna) já usadas na caixa.
    pages: o que passa da caixa vai para outra página, com o 02 do próprio jogo. -> (texto, at no fim)"""
    lines, (row, col) = [], at
    for line in text.split("{N}"):
        raw_seg = line
        first_max = cols - (0 if lines else col)
        seg_lines = []
        while width(line) > cols - (0 if (lines or seg_lines) else col):
            avail = cols - (0 if (lines or seg_lines) else col)
            cut = 0
            for m in re.finditer(r"(?<=[^ ]) +", line):
                if width(line[:m.start()]) > avail:
                    break
                cut = m.start()
            if not cut and (lines or seg_lines or not col):
                raise ValueError(f"palavra maior que a linha de {cols} colunas: {line[:60]}")
            seg_lines.append(line[:cut])
            line = line[cut:].lstrip(" ")
        seg_lines.append(line)
        if len(seg_lines) > 1 and "{LIMPA}" not in raw_seg and first_max > 0 and seg_lines[0]:
            seg_lines = syntactic_wrap_words(raw_seg.split(" "), cols, first_max, width, seg_lines)
        lines.extend(seg_lines)
    out = lines[0]
    if "{LIMPA}" in out:
        row, col, rows = 0, 0, 4 if pages else rows
    for line in lines[1:]:
        row += 1
        if row >= rows and not pages:
            raise ValueError(f"não cabe em {rows} linhas de {cols} colunas")
        out += "{N}" if row < rows else "{x02}"
        row = row if row < rows else 0
        if "{LIMPA}" in line:   # apaga também o nome: sobram as 4 linhas
            row, rows = 0, 4 if pages else rows
        out += line
    return out, (row, width(lines[-1]) + (0 if len(lines) > 1 else col))


def restore(src, t, tail):
    """Repõe o que quem traduz não vê: {N} das pontas e junto da troca de cor, e espaço que cola ou alinha."""
    for a, z in re.findall(r"(?=(\{N\}|\{x1\w\})(\{N\}|\{x1\w\}))", src):
        c = z if a == "{N}" else a
        if (a == "{N}") != (z == "{N}") and a + z not in t:
            t = re.sub(rf" *{re.escape(c)} *", lambda m: a + z, t, count=1)
    a, z = re.match(r"(\{N\})*", src)[0], re.search(r"(\{N\})*$", src)[0]
    t = ("" if t.startswith("{N}") else a) + t + (z if tail and not t.endswith("{N}") else "")
    plain, w = re.sub(r"\{\w+\}", "", src), width(src)
    if plain[-1:] in (" ", "\u3000") and "{N}" not in src:
        t = " " * ((w - width(t)) // 2) + t if plain[0] in (" ", "\u3000") else t
        t += " " * (w - width(t))
    return t


def fit(src, t, m):
    """Texto de campo com tamanho certo (menu, nome, lugar, descrição) -> como vai para o jogo."""
    cols, rows = m["box"] or (999, 1)
    if re.fullmatch(r"\{x16\}.*\{x17\}", src):   # número da página: o jogo escreve os algarismos nas posições 12 e 13
        label = re.fullmatch(r"\{x16\}(.*)\{x17\}", t)
        t = label[1].strip() if label else "x" * 99
        if width(t) > cols:
            raise ValueError(f"esperava {{x16}}, até {cols} colunas e {{x17}}")
        return f"{{x16}}{t:<13}{{x17}}"
    if m["cat"] in ("mapa", "missao"):   # {F16} aqui é quebra de linha; o nome fica centrado na moldura
        lines = wrap("{N}".join(x.strip() for x in re.split(r"\{N\}|\{F16\}", t)).removesuffix("{N}"), cols, rows)[0].split("{N}")
        return "{N}".join(" " * ((cols - width(x)) // 2 if cols == 12 else 0) + x for x in lines)
    if rest := re.search(r"[ \u3000]{2,}((?:[-+<]|%\d).*?)(\{N\})?$", src):   # "nome      +%2d": o valor fica na coluna do original
        label, found, _ = t.rpartition(rest[1])
        label, col = label.rstrip(), width(src[:rest.start(1)])
        if not found or width(label) >= col:
            raise ValueError(f"esperava até {col - 1} colunas e depois {rest[1]!r}")
        return label + " " * (col - width(label)) + src[rest.start(1):]
    if m["box"] == (20, 1) and "%" not in src:   # menu do título: centrado
        t = t.strip().center(20)
    lead = re.match(r" *", src)[0]
    if lead and src[-1] != " " and not t.startswith(" ") and (len(lead) == 1 or width(lead + t) <= cols):
        t = lead + t
    t = restore(src, t, True)
    if "%" in src:
        return t
    body = t.removesuffix("{N}")
    return wrap(body, cols, rows)[0] + t[len(body):]


def used(raw, m):
    """Bytes que contam para o limite: do nome de lugar, só a primeira linha vai para o save."""
    return len(raw.split(b"\1")[0]) if m["cat"] == "mapa" else len(raw)


def cola(antes, t):
    """Espaço entre dois pedaços da mesma linha: o jogo monta "All right," + prato + "it is.", e o lote não guarda espaço na ponta."""
    word = re.sub(r"\{(?!N\}|LIMPA)\w+\}", "", t)
    antes = re.sub(r"\{(?!N\}|x02)\w+\}", "", antes)
    junto = antes and antes[-1] not in " }" and word[:1].isascii() and (word[:1].isalnum() or word[:1] in "\"'($-") and not word.startswith("'s")
    return " " + t if junto else t


def pages(b, kind, texts):
    """texts: {início: tradução} das falas de um roteiro -> {início: texto quebrado}, com cada fala no ponto da caixa onde ela começa."""
    prev = F.follows(b, kind)
    more = {p for ps in prev.values() for p in ps}
    out, end, tail, us = {}, {}, {}, {u.start: u for u in F.units(b, kind)}
    for i in sorted(F.walk(b, kind)[0].values()):
        if i.op != 0x0F:
            continue
        at = max((end[p] for p in prev.get(i.pos, []) if p in end), default=(0, 0))
        antes = next((tail[p] for p in prev.get(i.pos, []) if tail.get(p)), "") if at[1] else ""
        s = i.pos + 1
        while s < i.end:
            u = us.get(s)
            if u:
                rows = 3 if u.speaker else 4
                if s in texts:
                    out[s], at = wrap(restore(u.text, texts[s] if u.text.startswith("{N}") else cola(antes, texts[s]), u.end == i.end - 1 and i.pos in more), COLS, rows, at, True)
                else:
                    lines = u.text.split("{N}")
                    at = (at[0] + len(lines) - 1) % rows, width(lines[-1]) + (at[1] if len(lines) == 1 else 0)
                antes, s = out.get(s, u.text), u.end
            if s != i.end - 1:
                antes = ""
            at, s = (at, s) if s == i.end - 1 else ((0, 0), s)
            s += 1
        end[i.pos], tail[i.pos] = at, antes
    return out


def widen(b, kind, edits):
    """Janela de escolha (3B, 57, 63): a largura é um byte do comando, e cresce até caber a maior opção."""
    us = F.units(b, kind)
    for i in F.walk(b, kind)[0].values():
        mine = [u for u in us if i.pos < u.start < i.end]
        if i.op in (0x3B, 0x57, 0x63) and any(u.start in edits for u in mine):
            _, p, old = i.args[0 if i.op == 0x63 else 1]
            need = 2 + max(width(F.to_text(edits[u.start][1] if u.start in edits else u.raw)[0]) for u in mine)
            if need > old:
                edits[p] = (p + 1, bytes([need]))


def insert(new, out, game=F.GAME):
    """new: {id: texto}. Levanta ValueError se algo não couber."""
    out = Path(out).resolve()
    if out == Path(game).resolve() or Path(game).resolve() in out.parents:
        raise ValueError("a saída não pode ser a cópia do jogo")
    scenes, manifest = X.extract(game)
    lines = {x["id"]: x for s in scenes.values() for x in s}
    names = {x["source"]: i for i, x in lines.items() if manifest[i]["cat"] == "nome"}
    new = {**new, **{names[a]: new[names[z]] for a, z in RENAME.items() if new.get(names[z], z) != z}}
    errors, edits = [f"{i}: id desconhecido" for i in new if i not in lines], {}
    for i, text in new.items():
        if i not in lines or text == lines[i]["source"]:
            continue
        m, src = manifest[i], lines[i]["source"]
        exe = m["places"][0][0] == "Ed3_win.exe"
        try:
            if m["box"] or exe:
                text = fit(src, text, m)
            raw = F.to_bytes(text)
        except (ValueError, UnicodeEncodeError) as x:
            errors.append(f"{i}: {x}")
            continue
        size = used(raw, m)
        if m["max_bytes"] and size > m["max_bytes"]:
            errors.append(f"{i}: {size} bytes, cabem {m['max_bytes']}")
        if re.findall(r"%[^%a-zA-Z]*[a-zA-Z]", text) != re.findall(r"%[^%a-zA-Z]*[a-zA-Z]", src):
            errors.append(f"{i}: os formatos % mudaram")
        for file, n, a, z in m["places"]:
            edits.setdefault(file, {}).setdefault(n, {})[a] = (z, raw if m["box"] or exe else text)
    todo = []
    for file, byentry in edits.items():
        if file == "Ed3_win.exe":
            continue
        k = int(file[6:8])
        es = F.lbdat.read(Path(game) / file)
        for n, ed in byentry.items():
            b = F.lbdat.unpack(es[n])[0]
            kind = F.kind_of(b, k << 12 | n)
            try:
                for a, t in pages(b, kind, {a: t for a, (_, t) in ed.items() if isinstance(t, str)}).items():
                    ed[a] = (ed[a][0], F.to_bytes(t))
            except ValueError as x:
                errors.append(f"{file}#{n}: {x}")
                continue
            carry(F.units(b, kind), ed)
            widen(b, kind, ed)
            r = F.rebuild(b, kind, ed)
            if len(r) > room(k << 12 | n, kind):
                errors.append(f"{file}#{n}: {len(r)} bytes, cabem {room(k << 12 | n, kind)}")
            # o extrator separa roteiro de tabela de sprite pelo múltiplo de 128
            es[n] = F.lbdat.pack(r + b"\0" if len(r) % 128 == 0 and k < 9 and k << 12 | n not in F.ROUND else r)
        todo.append((file, es))
    if errors:
        raise ValueError("\n".join(errors[:40]))
    out.mkdir(parents=True, exist_ok=True)
    for k in range(22):
        shutil.copyfile(F.pack_path(game, k), F.pack_path(out, k))
    for file, es in todo:
        (out / file).write_bytes(F.lbdat.join((Path(game) / file).read_bytes(), es))
    exe = (Path(game) / "Ed3_win.exe").read_bytes()
    texts = {a: raw for a, (_, raw) in edits.get("Ed3_win.exe", {}).get(0, {}).items()}
    (out / "Ed3_win.exe").write_bytes(patch_exe(exe, texts) if edits else exe)


def shape(b, kind):
    """O que não pode mudar: comandos em ordem e o alvo de cada ponteiro, contado em comandos e não em bytes."""
    ins, ptrs, spans = F.walk(b, kind)
    marks = sorted({*ins, *(s for s, _, _ in spans), *(e for _, e, _ in spans)})
    at = {p: i for i, p in enumerate(marks)}
    skip = "ptmquSD"
    code = [(at[p], i.op, [v for k, _, v in i.args if k not in skip]) for p, i in sorted(ins.items())]
    for _, op, args in code:   # a largura da janela de escolha cresce com o texto
        if op in (0x3B, 0x57, 0x63):
            args[0 if op == 0x63 else 1] = "largura"
    return code, [(k, at.get(F.u16(b, p), F.u16(b, p) if not 0 < F.u16(b, p) < len(b) else "perdido")) for p, k in sorted(ptrs.items())]


def long_text(i, x, m):
    """Texto de teste em inglês corrido, como a tradução chega: campo fixo cheio até o limite, fala com 1,5 vez o tamanho."""
    src = x["source"]
    keep = "".join(k for k in re.findall(r"\{\w+\}|%[^%a-zA-Z]*[a-zA-Z]", src) if k != "{N}")
    if not m["box"]:
        body = f"[{i}] " + "Long test line, " * 40
        return keep + body[:len(F.to_bytes(src)) * 3 // 2 + 8].strip()
    if src.startswith("{x16}"):
        return "{x16}Page number{x17}"
    rest = re.search(r"[ \u3000]{2,}((?:[-+<]|%\d).*?)(\{N\})?$", src)
    head, tail = "T" + i[-3:], rest[1] if rest else keep.replace("{F16}", "{F16}T")
    best = None
    for n in range(200):   # cresce até o campo recusar
        t = head + (" xxxx" * 40)[:n] + tail
        try:
            size = used(F.to_bytes(fit(src, t, m)), m)
        except ValueError:
            break
        if m["max_bytes"] and size > m["max_bytes"]:
            break
        best = t if t[-1] != " " else best
    return best or sys.exit(f"{i}: nenhum texto cabe")


def check_same(lines, base):
    names = [*(f"ED3_DT{k:02}.DAT" for k in range(22)), "Ed3_win.exe"]
    # a) sem mudança: arquivos iguais; e o caminho que regrava também devolve os mesmos bytes
    insert({i: x["source"] for i, x in lines.items()}, base / "igual")
    for f in names:
        assert (base / "igual" / f).read_bytes() == (F.GAME / f).read_bytes(), f
    scripts = 0
    for k in [*range(9), 12]:
        es = F.lbdat.read(F.pack_path(F.GAME, k))
        (base / "igual" / "x.dat").write_bytes(F.lbdat.join(F.pack_path(F.GAME, k).read_bytes(), es))
        assert (base / "igual" / "x.dat").read_bytes() == F.pack_path(F.GAME, k).read_bytes()
        for n, e in enumerate(es):
            b = F.lbdat.unpack(e)[0] if e else b""
            kind = F.kind_of(b, k << 12 | n)
            if kind:
                scripts += 1
                assert F.rebuild(b, kind, {u.start: (u.end, u.raw) for u in F.units(b, kind)}) == b, (k, n)
    print(f"a) {len(names)} arquivos iguais byte a byte; {scripts} roteiros regravados iguais")


def check_long(lines, manifest, base):
    # b) texto longo em tudo: relê igual, comandos e alvos iguais, tudo dentro da caixa
    read = lru_cache(None)(F.lbdat.read)
    new = {i: long_text(i, x, manifest[i]) for i, x in lines.items()}
    wrong = {x["source"]: i for i, x in lines.items() if x["source"] in RENAME and manifest[i]["cat"] == "nome"}
    right = {x["source"]: i for i, x in lines.items() if x["source"] in RENAME.values() and manifest[i]["cat"] == "nome"}
    insert(new, base / "longo")
    new.update({wrong[a]: new[right[z]] for a, z in RENAME.items()})
    fixed = {i: fit(lines[i]["source"], new[i], m) for i, m in manifest.items() if m["box"] or i[:2] == "x_"}
    want = {}
    for i, m in manifest.items():
        for file, n, a, _ in m["places"]:
            want.setdefault((file, n), []).append((a, fixed.get(i, new[i])))
    words = lambda ts: re.sub(r"(\{\w+\})", r" \1 ", " ".join(ts)).replace("{N}", " ").split()
    biggest = more = 0
    for (file, n), ts in want.items():
        if file.endswith("exe"):
            old, now = ((p / file).read_bytes() for p in (F.GAME, base / "longo"))
            text, seen = dict(ts), 0
            t = text[0x452358]
            text[ONE_ENEMY] = t[t.rindex("%c"):]
            strings = [*F.exe_strings(old), (ONE_ENEMY, b"", [0x40C219])]
            for a, _, refs in strings:
                for r in refs if a in text else []:
                    t = a - F.BASE if a in F.FIXED else struct.unpack_from("<I", now, r - F.BASE)[0] - F.BASE - 0xCF000 + len(old)
                    assert now[t:now.index(0, t)] == F.to_bytes(text[a]), hex(a)
                    seen += 1
            keep = {r + i for a, _, refs in strings if a in text for r in refs for i in range(4)}
            keep |= {a + i for a, n in F.FIXED.items() for i in range(n)}
            keep |= {a + i for a, _, _ in GROW for i in range(4)} | {i + F.BASE for i in range(0xE0, 0x2A0)}
            keep |= {a + i + F.BASE for a, (o, _) in LATIN.items() for i in range(len(o.encode("cp932")))}
            assert not [i for i in range(len(old)) if old[i] != now[i] and i + F.BASE not in keep]
            continue
        k = int(file[6:8])
        old, now = (F.lbdat.unpack(read(p / file)[n])[0] for p in (F.GAME, base / "longo"))
        kind = F.kind_of(old, k << 12 | n)
        us = F.units(now, kind)
        assert words(t for _, t in sorted(ts)) == words(u.text for u in us), (file, n)
        more += len(us) - len(ts)
        wiped = 0
        for u in us:
            rows = u.text.removesuffix("{N}").split("{N}")
            wiped = u.end if "{LIMPA}" in u.text or u.start == wiped + 1 else 0   # o nome sai e não volta nas páginas seguintes
            assert len(rows) <= (3 if u.speaker and u.what == "fala" and not wiped else 4) and max(map(width, rows)) <= COLS, (file, n, u.text)
        a, b = shape(old, kind), shape(now, kind)
        assert a == b and not any(t == "perdido" for _, t in b[1]), (file, n)
        biggest = max(biggest, len(now))
    print(f"   executável: {len(text)} textos, {seen} ponteiros, nenhum outro byte mudou")
    print(f"b) {len(new)} textos longos relidos iguais, {len(want) - 1} roteiros com os mesmos comandos e alvos; {more} páginas a mais; maior: {biggest} bytes")


def check_wrap():
    # c) quebra entre palavras, página, {N} do texto, continuação na mesma caixa e campos de tamanho certo
    w = lambda *a, **k: wrap(*a, **k)[0]
    ten = "aaaa bbbb cccc dddd"
    assert w(ten, 10, 3, pages=True) == "aaaa bbbb{N}cccc dddd" and w("aaaa bbbb", 9, 1) == "aaaa bbbb"
    assert w(f"{ten} {ten}", 10, 3, pages=True) == "aaaa bbbb{N}cccc dddd{N}aaaa bbbb{x02}cccc dddd"
    assert w("um{N}dois{N}{N}  tres", 10, 4, pages=True) == "um{N}dois{N}{N}  tres"   # poema: nada muda
    assert w("{x14}o {ITEM} aqui", 18, 3, pages=True) == "{x14}o {ITEM}{N}aqui"   # nome do item conta 16 colunas
    assert w("aaaa bbbb", 10, 3, (2, 6), True) == "aaaa{x02}bbbb" and w("bbbb", 10, 3, (0, 8), True) == "{N}bbbb"
    assert w("a{N}{LIMPA}b{N}c{N}d{N}e{N}f", 10, 3, pages=True) == "a{N}{LIMPA}b{N}c{N}d{N}e{x02}f"
    for bad in (lambda: w(ten, 10, 1), lambda: w("x" * 11, 10, 3)):
        try:
            bad()
        except ValueError:
            continue
        raise AssertionError("aceitou texto que não cabe")
    box = lambda c, r, cat="ui": {"box": (c, r), "cat": cat}
    assert restore("{x18}《題》{N}{x1F}本文{N}", "{x18}<Title> {x1F}Body", True) == "{x18}<Title>{N}{x1F}Body{N}"
    assert restore("{x18}《題》{x1F}{N}本文", "{x18}<Title>{x1F} Body", False) == "{x18}<Title>{x1F}{N}Body"
    assert F.to_bytes(fit("{x16}ページ番号   {x17}", "{x16}Page{x17}", box(11, 1))) == b"\x16Page         \x17"
    assert fit("賢さ       +%2d%c", "Wisdom +%2d%c", box(17, 1)) == "Wisdom     +%2d%c"
    assert fit("攻撃力    ---{N}", "Attack ---", box(13, 1)) == "Attack    ---{N}"
    assert fit("効 果 音　　　　< >", "Sound < >", box(19, 1)) == "Sound           < >"
    assert fit(" 魔力", "Magic", box(14, 1)) == " Magic" and fit("背  景        ", "Scenery", box(14, 1)) == "Scenery       "
    assert fit("  第 １ 章  {F16}テグラの宝石", "Chapter 1{F16}Tegula Gem", box(12, 2, "missao")) == " Chapter 1{N} Tegula Gem"
    print("c) quebra, página e campos certos")


def check(parts):
    base = F.ROOT / "work" / "tmp" / "ed3"
    scenes, manifest = X.extract()
    lines = {x["id"]: x for s in scenes.values() for x in s}
    if "a" in parts:
        check_same(lines, base)
    if "b" in parts:
        check_long(lines, manifest, base)
    if "c" in parts:
        check_wrap()
    if "d" in parts:
        imagens.confere(images, "ed3")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--check"]:   # "--check a", "--check b", "--check c" e "--check d" (imagens) podem rodar ao mesmo tempo
        check(sys.argv[2:] or "cabd")
    elif len(sys.argv) == 3:
        src = Path(sys.argv[1])
        texts = {}
        for p in sorted(src.glob("*.json")) if src.is_dir() else [src]:
            texts.update(json.loads(p.read_text("utf-8")))
        insert(texts, sys.argv[2])
        imagens.grava(images, "ed3", sys.argv[2], [*(f"ED3_DT{k:02}.DAT" for k in range(22)), "Ed3_win.exe"])
        images.faixas(sys.argv[2])
    else:
        sys.exit(__doc__)
