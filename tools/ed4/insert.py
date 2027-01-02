"""Regrava os textos do ED4 numa pasta de saída, nunca em cima de work/game.
Uso: python -X utf8 -I tools/ed4/insert.py TEXTOS.json SAIDA   TEXTOS = {id: texto com etiquetas}
     python -X utf8 -I tools/ed4/insert.py --check             provas: volta idêntica, texto mais longo e imagens
Também grava os PNGs de traducao/ed4/imagens.
"""
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "ed4")]
import imagens  # noqa: E402
import images  # noqa: E402
import lbdat  # noqa: E402
import script  # noqa: E402
from syntactic_wrap import syntactic_wrap_words  # noqa: E402
from extract import (EXES, FIGHTER_NAME, GAME, OUT, PLACE_NAME, TABLES, cstr, dialog_texts, dialogs,  # noqa: E402
                     exe_strings, plain, rich, sections, u16, u32, untag)

FAR = 0x05  # comando que nenhum roteiro usa; no exe novo ele segue lendo o roteiro na seção .ptbr
FAR_AT = 0x4DB130 + 4 * FAR
JUMP, MENU, SPEAK, WAIT, CLEAR, BOOK, NEXT = 0x02, 0x1E, 0x44, 0x46, 0x48, 0x74, 0x75
TURN = {SPEAK: bytes([WAIT, CLEAR]), BOOK: bytes([NEXT])}  # o que o próprio jogo põe entre duas páginas
FONTS = {12: 45, 14: 50, 16: 46}  # letra pronta de 0x20 a 0x7F: tamanho -> entrada do SYSTEM
TALK_BOX, BOOK_BOX = (480, 3), (368, 14)  # pontos de largura, linhas; fala sem nome tem uma linha a mais
MENU_COLS = 62  # colunas de 8 pontos até a moldura direita
TALK_TOP = 368  # ponto da tela em que a caixa da fala começa
MEMBER_TEXT = 255  # o comando 85 copia o texto para 256 bytes (0x4706DD)
PACKS = ("SCENARIO.DAT", "SYSTEM.DAT", "BATTLE.DAT")
SCRIPTS = {("SYSTEM.DAT", 36), ("SYSTEM.DAT", 40), ("BATTLE.DAT", 361)}


def write_pack(src, new):
    """Pacote com as entradas de new = {número: dados} trocadas; as outras ficam com os bytes originais."""
    return lbdat.join(src.read_bytes(), [lbdat.pack(new[i]) if i in new else e for i, e in enumerate(lbdat.read(src))])


def code(file, entry, d):
    """Roteiro da entrada -> (ponteiros, instruções)."""
    if file == "SCENARIO.DAT" or entry == 36:
        refs, starts, end = script.header(d)
        ins = script.linear(d, min(starts), end)
    else:
        refs, ins = [], script.linear(d, 0, len(d))
    return refs + [(p, t) for i in ins for p, t in i.refs if t or i.op != 0x89], ins


def width(s, size=16):
    """Largura em pontos de um texto com etiquetas. Única conta de largura: trocar aqui quando a letra for proporcional."""
    n = 0
    for x in re.split(r"(\{[^}]*\})", s):
        if x in ("{P}", "{G}"):
            size = 16 if x == "{P}" else 24
        else:
            n += len({"{QUEM}": "W" * 12, "{MAGIA}": "W" * 20, "{NUM}": "999999 Rose"}.get(x, "W" * 20 if x.startswith("{ITEM") else re.sub(r"\{.*", "", x)).encode("cp932")) * size // 2
    return n


def wrap(s, box):
    """Texto -> linhas que cabem em box pontos; o {N} de quem traduziu fica onde está."""
    out = []
    for part in s.split("{N}"):
        seg_lines = []
        line = None
        for w in part.split(" "):
            t = w if line is None else f"{line} {w}"
            if line and line.strip() and width(t) > box:
                seg_lines.append(line.rstrip())
                t = w
            line = t
        seg_lines.append(line)
        if wide := [x for x in seg_lines if width(x) > box]:
            raise ValueError(f"não cabe na largura de {box} pontos: {wide[0]!r}")
        if len(seg_lines) > 1 and "{G}" not in part and "{P}" not in part:
            seg_lines = syntactic_wrap_words(part.split(" "), box, box, width, seg_lines)
        out.extend(seg_lines)
    return out


def pages(s, box, rows):
    """Texto -> páginas de até rows linhas; troca de página em fim de frase sempre que dá."""
    out, cur = [], ""
    for t in [s] if "{N}" in s else re.split(r"(?:(?<=[.!?])|(?<=[.!?][\"')]))(?<!Mr\.)(?<!Mrs\.)(?<!Dr\.)(?<!St\.) +(?=\S)", s):
        lines = wrap(f"{cur} {t}" if cur else t, box)
        if len(lines) > rows and cur and len(wrap(t, box)) <= rows:
            out.append(cur)
            lines = [t]
        while len(lines) > rows:
            out.append("{N}".join(lines[:rows]))
            lines = lines[rows:]
        cur = ("{N}" if "{N}" in s else " ").join(lines)
    return ["{N}".join(wrap(p, box)) for p in [*out, cur]]


def limits():
    f = ROOT / "traducao" / "ed4" / "limites.json"
    return {k: v for k, v in json.loads(f.read_text("utf-8")).items() if v}


def limit(notes, lim):
    """(letras, linhas) do campo, pela mesma regra de Jogo.limite em tools/lote.py."""
    cat, box = (re.search(rf"\b{k}=(\w+)", notes) for k in ("cat", "caixa"))
    d = f"{cat[1]}_descricao"
    out = lim.get(box[1] if box and box[1] in lim else d if d in lim and "descri" in notes else cat[1])
    top = re.search(r"max_bytes=(\d+)", notes)
    return [int(top[1]), 1] if top and (not out or int(top[1]) < out[0]) else out


def lay(row, s, lim):
    """Tradução de uma linha -> textos como vão para o jogo: um, ou um por página. Recusa o que não cabe."""
    src, notes = row["source"], row["notes"]
    if s == src or not plain(src):  # nome vazio é conferido pelo jogo (0x40DE1B)
        return [src]
    if re.search(r"opção \d+/", notes):
        if "{N}" in s or width(s) > 8 * MENU_COLS - 32:
            raise ValueError(f"opção de menu: uma linha de até {MENU_COLS - 4} letras: {s!r}")
        return [s]
    if "página de livro" in notes:
        return pages(s, *BOOK_BOX)
    if re.search(r"file=(SCENARIO|SYSTEM.DAT#0036|BATTLE.DAT#0361)", notes) and "cat=nome" not in notes:
        box, rows = TALK_BOX
        rows += not row["speaker"]
        top = re.match(r"((?:\{[CKPG]\d*\})*)\{N\}", src)  # narração que começa na segunda linha
        head = re.match(r"(?:\{[CKPG]\d*\})*", s)[0]
        if top and not s.startswith(head + "{N}") and len(wrap(s, box)) < rows:
            s = head + "{N}" + "{N}".join(wrap(s[len(head):], box))
        out = pages(s, box, rows)
        if "uma vez por pessoa" in notes and (out[1:] or len(untag(out[0])) > MEMBER_TEXT):
            raise ValueError("texto por pessoa do grupo: só uma página")
        return out
    m = limit(notes, lim)
    if not m:
        return [s]
    out = wrap(s, 8 * m[0])
    if len(out) > m[1]:
        raise ValueError(f"ocupa {len(out)} linhas de {m[0]} letras, cabem {m[1]}: {s!r}")
    if "caixa=rotulo" in notes:
        out[0] = out[0].ljust(m[0])  # o número vem logo depois do rótulo
    return ["{N}".join(out)]


def put_script(file, entry, d, texts, far):
    """texts = {posição: [página em bytes]}. Nenhum comando muda de posição: o save guarda a posição dentro do roteiro.
    O comando com texto novo vira `05 u24`, que segue em far, e lá um 02 volta para o comando seguinte."""
    out, left = bytearray(d), set(texts)
    for i in code(file, entry, d)[1]:
        left -= {a for a, _ in i.texts}
        if all(texts.get(a, [d[a:b]]) == [d[a:b]] for a, b in i.texts):
            continue
        new = [texts.get(a, [d[a:b]]) for a, b in i.texts]
        if any(0 in t for p in new for t in p):
            raise ValueError(f"{file}#{entry}: cor 0 não pode em roteiro: {new!r}")
        head = d[i.at:i.texts[0][0]]
        if i.op == MENU:  # coluna, linha, largura em letras, opções
            x, y, w, *rest = struct.unpack_from("<5H", head, 1)
            w += max(len(p[0]) for p in new) - max(b - a for a, b in i.texts) + 1  # a letra da remasterização passa um pouco da conta de 8 pontos
            head = head[:1] + struct.pack("<5H", min(x, (MENU_COLS - w) // 2), y, w, *rest)
            body = head + b"".join(p[0] + b"\0" for p in new) + b"\0"
        else:
            body = TURN.get(i.op, b"").join(head + t + b"\0" for t in new[0])
        out[i.at:i.end] = (bytes([FAR]) + len(far).to_bytes(3, "little")).ljust(i.end - i.at, b"\0")
        far += body + struct.pack("<BH", JUMP, i.end)
    if left:
        raise ValueError(f"{file}#{entry}: não há texto em {left}")
    return bytes(out)


# Original Falcom bitmap glyphs with wrong height/width (size, char, top_y, rows) — replaces exact original cells.
FIX_GLYPHS = (
    (16, "w", 6, "##.#.##/#..#..#/#..#..#/#..#..#/#.#.#.#/#.#.#.#/.#...#./.#...#."),
    (12, "r", 4, "##.##/.##.#/.#/.#/.#/###"),
    (12, "s", 4, ".###/#...#/.##/...#/##..#/#.##"),
    (14, "W", 1, "##.#.##/#..#..#/#..#..#/#..#..#/#.#.#.#/#.#.#.#/#.#.#.#/.#...#./.#...#./.#...#./.#...#."),
)


def put_font(d, size):
    """Desenha os sinais que faltam na letra pronta: 32 bytes por letra, 2 por linha, só o primeiro usado (0x479050)."""
    d = bytearray(d)
    for row in (ROOT / "tools" / "ed4" / "letras.txt").read_text("ascii").splitlines():
        n, c, top, art = row.split(" ", 3)
        p = 32 * (ord(c) - 32)
        if int(n) == size:
            assert not any(d[p:p + 32]) and int(top) + art.count("/") < size, row
            for y, x in enumerate(art.split("/"), int(top)):
                d[p + 2 * y] = int(x.translate(str.maketrans(".#", "01")).ljust(8, "0"), 2)
    for n, c, top, art in FIX_GLYPHS:
        if n == size:
            p = 32 * (ord(c) - 32)
            assert top + art.count("/") < size, (n, c)
            d[p:p + 32] = bytes(32)
            for y, x in enumerate(art.split("/"), top):
                d[p + 2 * y] = int(x.translate(str.maketrans(".#", "01")).ljust(8, "0"), 2)
    return bytes(d)


def table_refs(file, entry, d):
    base, step, count, cols, _ = TABLES[file, entry]
    spots = [base + r * step + c for r in range(count) for c in cols]
    return [(p, u16(d, p)) for p in spots if u16(d, p)]


def put_table(file, entry, d, texts):
    d, edits = bytearray(d), []
    for a, b in texts.items():
        limit = PLACE_NAME[2] if entry == 34 and a < TABLES[file, entry][1] * TABLES[file, entry][2] else FIGHTER_NAME[1] if (file, entry) not in TABLES else 0
        if not limit:
            if rich(b + b"\0", 0) != b:
                raise ValueError(f"byte 0 no meio do texto: {b!r}")
            edits.append((a, a + len(rich(d, a)), b))
        elif entry == 34 and b[:1].isdigit():
            raise ValueError(f"nome de lugar não pode começar com algarismo, a lista de saves trava (0x4975CF): {b!r}")
        elif len(b) < limit and 0 not in b:
            d[a:a + limit] = b.ljust(limit, b"\0") if b != cstr(d, a) else d[a:a + limit]
        else:
            raise ValueError(f"{file}#{entry}: {b!r} passa de {limit - 1} bytes")
    return script.relink(bytes(d), table_refs(file, entry, d) if edits else [], edits)[0]


# comando 05: a leitura do roteiro pula para FAR_TEXT + u24
FAR_CODE = bytes.fromhex(
    "8B442404 8B5008 035104"        # eax = quadro, edx = endereço do comando (posição + base do roteiro)
    "8B5201 81E2FFFFFF00 81C2")     # edx = u24 depois do comando + endereço de FAR_TEXT, posto por put_exe
FAR_BACK = bytes.fromhex("2B5104 895008 32C0 C20400")  # posição = edx - base; devolve al = 0


def put_exe(d, texts, far):
    """Texto que cabe fica no lugar; maior vai para uma seção nova, com os ponteiros trocados."""
    out, strings = bytearray(d), exe_strings(d)
    pe, align = u32(d, 60), 0x1000
    base, (_, last, _, _) = u32(d, pe + 52), max(sections(d), key=lambda s: s[1])
    table = pe + 24 + u16(d, pe + 20)
    count = u16(d, pe + 6)
    size = max(u32(d, table + 40 * i + 8) for i in range(count) if u32(d, table + 40 * i + 12) == last)
    new_va, blob = (last + size + align - 1) // align * align, bytearray()
    data = next(s for s in sections(d) if s[0] == b".data")
    for va, b in texts.items():
        if not isinstance(va, int):
            continue
        old, refs = strings[va]
        if 0 in b:
            raise ValueError(f"byte 0 no meio do texto: {b!r}")
        if re.findall(rb"%[-0-9]*[a-z(]", b) != re.findall(rb"%[-0-9]*[a-z(]", old):
            raise ValueError(f"códigos de formato diferentes: {old!r} -> {b!r}")
        if len(b) <= len(old):
            p = va - base - data[1] + data[3]
            out[p:p + len(old)] = b.ljust(len(old), b"\0")
            continue
        for q in refs:
            struct.pack_into("<I", out, q, base + new_va + len(blob))
        blob += b + b"\0"
    windows = {}
    for (num, n), b in ((k, b) for k, b in texts.items() if isinstance(k, tuple)):
        windows.setdefault(num, {})[n] = b
    for num, leaf, w in dialogs(d) if windows else ():
        if num in windows:
            new = put_dialog(w, windows[num])
            if new == w:
                continue
            blob += bytes(-len(blob) % 4)
            struct.pack_into("<2I", out, leaf, new_va + len(blob), len(new))
            blob += new
    if far:
        at = base + new_va + len(blob)
        struct.pack_into("<I", out, FAR_AT - base, at)
        blob += FAR_CODE + struct.pack("<I", at + len(FAR_CODE) + 4 + len(FAR_BACK)) + FAR_BACK + far
    if not blob:
        return bytes(out)
    out += bytes(-len(out) % align)
    raw = len(blob) + -len(blob) % align
    struct.pack_into("<8s6I2HI", out, table + 40 * count, b".ptbr", len(blob), new_va, raw, len(out), 0, 0, 0, 0, 0x60000060)
    struct.pack_into("<H", out, pe + 6, count + 1)
    struct.pack_into("<I", out, pe + 80, new_va + raw)
    return bytes(out + blob.ljust(raw, b"\0"))


def put_dialog(b, new):
    """Troca textos da janela; cada controle começa em múltiplo de 4, então a sobra é refeita."""
    ex = u16(b, 2) == 0xFFFF
    spots = {n: (a, z) for n, (a, z, _) in enumerate(dialog_texts(b))}
    starts, p = control_starts(b), 0
    out = bytearray()
    for k, s in enumerate([*starts, len(b)]):
        part = b[p:s] if k == len(starts) else b[p:starts[k]]
        for n in sorted(spots, reverse=True):
            a, z = spots[n]
            if p <= a < s and n in new:
                part = part[:a - p] + new[n].decode("cp932").encode("utf-16-le") + part[z - p:]
        if k and k <= len(starts):
            out += bytes(-len(out) % 4)
        # sobra antiga do alinhamento sai; a nova entra na volta seguinte
        end = control_end(b, p, ex) if k else head_end(b)
        out += part[:len(part) - (s - end)] if s >= end else part
        p = s
    return bytes(out)


def _skip(b, p):
    if u16(b, p) == 0xFFFF:
        return p + 4
    while u16(b, p):
        p += 2
    return p + 2


def head_end(b):
    ex = u16(b, 2) == 0xFFFF
    p = _skip(b, _skip(b, _skip(b, 26 if ex else 18)))
    return _skip(b, p + (6 if ex else 2)) if u32(b, 12 if ex else 0) & 0x40 else p


def control_end(b, p, ex):
    p = _skip(b, _skip(b, p + (24 if ex else 18)))
    return p + 2 + u16(b, p)


def control_starts(b):
    ex = u16(b, 2) == 0xFFFF
    out, p = [], head_end(b)
    for _ in range(u16(b, 16 if ex else 8)):
        out.append(p + 3 & ~3)
        p = control_end(b, out[-1], ex)
    return out


def build(texts):
    """{id: texto} -> {caminho dentro do jogo: bytes} só com os arquivos que mudaram."""
    todo, places, rows, lim, bad = {}, manifest()["texts"], sources(), limits(), []
    for i, s in texts.items():
        try:
            new = [untag(p) for p in lay(rows[i], s, lim)]
        except ValueError as x:
            bad.append(f"{i}: {x}")
            continue
        for file, entry, at in places[i]:
            key = (file, entry) if file in PACKS else (file, "exe")
            spot = (int(entry[3:]), at) if isinstance(entry, str) and entry.startswith("dlg") else at
            todo.setdefault(key, {})[spot] = new if file == PACKS[0] or key in SCRIPTS else new[0]
    if bad:
        raise SystemExit("\n".join([f"{len(bad)} textos recusados", *bad]))
    out, far = {}, bytearray()
    for f in PACKS:
        raw, new = lbdat.read(GAME / "LIB" / f), {}
        for (file, entry), t in todo.items():
            if file == f:
                d = lbdat.unpack(raw[entry])[0]
                new[entry] = put_script(f, entry, d, t, far) if f == PACKS[0] or (f, entry) in SCRIPTS else put_table(f, entry, d, t)
                if new[entry] == d:
                    del new[entry]
        if f == "SYSTEM.DAT" and any(s != rows[i]["source"] for i, s in texts.items()):
            new |= {e: put_font(lbdat.unpack(raw[e])[0], size) for size, e in FONTS.items()}
        out[f"LIB/{f}"] = write_pack(GAME / "LIB" / f, new)
    for f in EXES:
        out[f] = put_exe((GAME / f).read_bytes(), todo.get((f, "exe"), {}), far if f == EXES[0] else b"")
    return out


def insert(texts, dst):
    dst = Path(dst).resolve()
    if dst == GAME or GAME in dst.parents:
        raise SystemExit("a saída não pode ficar dentro de work/game")
    for f, b in build(texts).items():
        (dst / f).parent.mkdir(parents=True, exist_ok=True)
        (dst / f).write_bytes(b)


def manifest():
    return json.loads((OUT / "manifest.json").read_text("utf-8"))


def sources():
    return {r["id"]: r for f in sorted((OUT / "scenes").glob("*.json")) for r in json.loads(f.read_text("utf-8"))}


def longer(row, lim):
    """Texto de prova: bem maior, com palavras de tamanhos diferentes, ou o maior que o campo aceita."""
    s, m = row["source"], limit(row["notes"], lim)
    words = "Texto de prova maior, com palavras de tamanhos diferentes. Outra frase aqui! "
    if "manter os %" in row["notes"] or not plain(s):
        return s
    if re.search(r"opção \d+/", row["notes"]):
        return words[:20]
    if m:
        return " ".join(["X" * m[0]] * m[1])
    return s.split("{N}")[0] + " " + (words * 20)[:3 * len(plain(s)) + 4].strip()


def read_back(files, texts):
    """Relê cada lugar pelo caminho que o jogo usa. Roteiro: todo comando na mesma posição e com os mesmos bytes, menos os de texto."""
    bad, jumps, reads, fars, turns = [], 0, 0, 0, 0
    by, places, rows, lim = {}, manifest()["texts"], sources(), limits()
    for i, ps in places.items():
        for f, e, a in ps:
            by.setdefault((f, e), {})[a] = [untag(p) for p in lay(rows[i], texts[i], lim)]
    exe = files[EXES[0]]
    base, data = u32(exe, u32(exe, 60) + 52), max(sections(exe), key=lambda x: x[1])
    at = u32(exe, FAR_AT - base) - base - data[1] + data[3]
    n = at + len(FAR_CODE)
    assert exe[at:n] == FAR_CODE and exe[n + 4:n + 4 + len(FAR_BACK)] == FAR_BACK
    far = exe[u32(exe, n) - base - data[1] + data[3]:]
    for f in PACKS:
        old, new = lbdat.read(GAME / "LIB" / f), read_bytes(files[f"LIB/{f}"])
        for (file, e), want in by.items():
            if file != f:
                continue
            a, b = lbdat.unpack(old[e])[0], lbdat.unpack(new[e])[0]
            if f == PACKS[0] or (f, e) in SCRIPTS:
                if len(a) != len(b):
                    bad.append((f, e, "tamanho do roteiro"))
                p = 0
                for i in code(f, e, a)[1]:
                    if b[i.at] != FAR:
                        got = [[b[x:y]] for x, y in i.texts]
                    else:  # segue o desvio até o 02 que volta
                        q, got = int.from_bytes(b[i.at + 1:i.at + 4], "little"), []
                        while far[q] != JUMP:
                            j = script.Ins(far, q)
                            got += [far[x:y] for x, y in j.texts]
                            if j.op not in (i.op, *TURN.get(i.op, b"")):
                                bad.append((f, e, f"comando {j.op:02x} em {i.at:#x}"))
                            q = j.end
                        if u16(far, q + 1) != i.end:
                            bad.append((f, e, f"volta de {i.at:#x}"))
                        if i.op != MENU and i.args[1:-1]:
                            bad.append((f, e, f"argumento perdido em {i.at:#x}"))
                        got = [[t] for t in got] if i.op == MENU else [got]
                        fars += 1
                        turns += len(got[0]) - 1
                        if a[p:i.at] != b[p:i.at]:
                            bad.append((f, e, f"bytes antes de {i.at:#x}"))
                        p = i.end
                    if got != [want.get(x, [a[x:y]]) for x, y in i.texts]:
                        bad.append((f, e, hex(i.at), got))
                    reads += len(got)
                if a[p:] != b[p:]:
                    bad.append((f, e, "bytes do fim"))
                continue
            want = {p: t[0] for p, t in want.items()}
            if (f, e) in TABLES:
                fixed = TABLES[f, e][1] * TABLES[f, e][2] + TABLES[f, e][0]
                for (_, x), (_, y) in zip(table_refs(f, e, a), table_refs(f, e, b)):
                    jumps += 1
                    reads += 1
                    if rich(b, y) != want.get(x, rich(a, x)):
                        bad.append((f, e, hex(x)))
                bad += [(f, e, hex(p)) for p, t in want.items() if p < fixed and cstr(b, p) != t]
            else:
                bad += [(f, e, hex(p)) for p, t in want.items() if cstr(b, p) != t]
                reads += len(want)
    for f in EXES:
        a, b = (GAME / f).read_bytes(), files[f]
        base = u32(b, u32(b, 60) + 52)
        secs = list(sections(b))
        olds = exe_strings(a)
        for va, (t, *_) in by.get((f, "exe"), {}).items():
            for q in olds[va][1]:
                reads += 1
                p = u32(b, q) - base
                s = next(s for s in secs if s[1] <= p < s[1] + max(s[2], 1))
                if cstr(b, p - s[1] + s[3]) != t:
                    bad.append((f, hex(va)))
        for num, leaf, w in dialogs(a):
            p = u32(b, leaf)
            s = next(s for s in secs if s[1] <= p < s[1] + s[2])
            w2 = b[p - s[1] + s[3]:][:u32(b, leaf + 4)]
            want, had = by.get((f, f"dlg{num}"), {}), dialog_texts(w)
            got = dialog_texts(w2)
            reads += len(got)
            if [want[n][0].decode("cp932") if n in want else x[2] for n, x in enumerate(had)] != [x[2] for x in got]:
                bad.append((f, f"dlg{num}", [x[2] for x in got][:3]))
            if [w[x:x + 18] for x in control_starts(w)] != [w2[x:x + 18] for x in control_starts(w2)]:
                bad.append((f, f"dlg{num}", "controles"))
    return bad, jumps, reads, fars, turns


def read_bytes(b):
    tmp = ROOT / "work" / "tmp" / "ed4" / "check.dat"
    tmp.write_bytes(b)
    return lbdat.read(tmp)


def check_pages():
    """Quebra entre palavras, na largura, sem perder texto; página cheia continua na seguinte."""
    long = "Well, well, well. " + "I never thought that I would see the two of you standing here again, of all places. " * 3 + "Go."
    for box, rows in (TALK_BOX, (480, 4), BOOK_BOX, (80, 2)):
        out = pages(long, box, rows)
        assert " ".join(out).replace("{N}", " ") == long
        assert all(len(p.split("{N}")) <= rows and all(width(x) <= box for x in p.split("{N}")) for p in out)
    assert pages("One line.{N}Another.{N}{N}Last.", 480, 3) == ["One line.{N}Another.{N}", "Last."]
    assert pages("a" * 58 + ". Mr. Bo is a very long name for such a short man to have.", 480, 1) == ["a" * 58 + ".", "Mr. Bo is a very long name for such a short man to have."]
    assert width("{C2}abc{G}de{P}f") == 4 * 8 + 2 * 12
    try:
        wrap("a" * 61, 480)
    except ValueError:
        return
    raise AssertionError("palavra maior que a caixa passou")


def check_menus():
    """Janela de escolha: presa ao mapa pela linha e pela altura do comando 1E (0x470B34), que a tradução não muda. Devolve o ponto mais baixo."""
    low = []
    for f in PACKS:
        for e, raw in enumerate(lbdat.read(GAME / "LIB" / f)):
            if raw and (f == PACKS[0] or (f, e) in SCRIPTS):
                d = lbdat.unpack(raw)[0]
                low += [(16 * u16(d, i.at + 3) + 20 * u16(d, i.at + 7) + 32, f, e, hex(i.at)) for i in code(f, e, d)[1] if i.op == MENU]  # 32: canto do mapa e moldura
    assert max(low)[0] <= TALK_TOP, f"escolha cobre a fala: {max(low)}"
    return len(low), max(low)[0]


def check_fonts():
    raw = lbdat.read(GAME / "LIB" / "SYSTEM.DAT")
    for n, c, top, art in FIX_GLYPHS:
        data = put_font(lbdat.unpack(raw[FONTS[n]])[0], n)
        p = 32 * (ord(c) - 32)
        rows = [data[p + 2 * y] for y in range(n)]
        ys = [y for y, v in enumerate(rows) if v]
        assert ys and ys[0] == top and ys[-1] == top + art.count("/"), (n, c, ys)
        mask = 0
        for v in rows:
            mask |= v
        if n == 14 and c == "W":
            assert mask == 0xFE, f"14px W width mask {mask:#x}"


def check():
    check_fonts()
    check_pages()
    places, src, lim = manifest()["texts"], sources(), limits()
    assert set(places) == set(src), "manifesto e cenas não batem"
    same = build({i: r["source"] for i, r in src.items()})
    diff = [f for f, b in same.items() if b != (GAME / f).read_bytes()]
    print("a) sem mudança:", "FALHOU " + str(diff) if diff else f"{len(same)} arquivos byte a byte iguais")
    texts = {i: longer(r, lim) for i, r in src.items()}
    bad, jumps, reads, fars, turns = read_back(build(texts), texts)
    print("b) texto maior:", f"FALHOU {len(bad)} {bad[:5]}" if bad else f"{reads} leituras iguais, todo comando na mesma posição, {fars} comandos 05, {turns} páginas a mais, {jumps} ponteiros de tabela")
    print("c) janela de escolha: %d, a mais baixa acaba no ponto %d da tela; a fala começa no %d" % (*check_menus(), TALK_TOP))
    imagens.confere(images, "ed4")
    return not diff and not bad


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        sys.exit(not check())
    insert(json.loads(Path(sys.argv[1]).read_text("utf-8")), sys.argv[2])
    imagens.grava(images, "ed4", sys.argv[2], [*(f"LIB/{f}" for f in PACKS), *EXES])
