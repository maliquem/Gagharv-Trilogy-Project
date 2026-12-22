"""Regrava os textos do ED4 numa pasta de saída, nunca em cima de work/game.
Uso: python -X utf8 -I tools/ed4/insert.py TEXTOS.json SAIDA   TEXTOS = {id: texto com etiquetas}
     python -X utf8 -I tools/ed4/insert.py --check             provas: volta idêntica e texto mais longo
"""
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "ed4")]
import lbdat  # noqa: E402
import script  # noqa: E402
from extract import (EXES, FIGHTER_NAME, GAME, OUT, PLACE_NAME, TABLES, cstr, dialog_texts, dialogs,  # noqa: E402
                     exe_strings, plain, rich, sections, tag, u16, u32, untag)

FAR = 0x05  # comando que nenhum roteiro usa; o exe novo lê nele um texto guardado depois de 64 KB
FAR_AT = 0x4DB130 + 4 * FAR
PACKS = ("SCENARIO.DAT", "SYSTEM.DAT", "BATTLE.DAT")
SCRIPTS = {("SYSTEM.DAT", 36), ("SYSTEM.DAT", 40), ("BATTLE.DAT", 361)}
SPEAK = 0x44


def write_pack(src, new):
    """Pacote com as entradas de new = {número: dados} trocadas; as outras ficam com os bytes originais."""
    raw = src.read_bytes()
    entries = [lbdat.pack(new[i]) if i in new else e for i, e in enumerate(lbdat.read(src))]
    n, pos, table = len(entries), 20 + 4 * len(entries), []
    for i, e in enumerate(entries):
        table.append(pos if u32(raw, 16 + 4 * i) else 0)  # vazia pode ter posição, igual à da seguinte
        pos += len(e)
    return raw[:16] + struct.pack(f"<{n}I", *table) + raw[16 + 4 * n:20 + 4 * n] + b"".join(entries)


def code(file, entry, d):
    """Roteiro da entrada -> (ponteiros, instruções)."""
    if file == "SCENARIO.DAT" or entry == 36:
        refs, starts, end = script.header(d)
        ins = script.linear(d, min(starts), end)
    else:
        refs, ins = [], script.linear(d, 0, len(d))
    return refs + [(p, t) for i in ins for p, t in i.refs if t or i.op != 0x89], ins


def put_script(file, entry, d, texts):
    """texts = {posição: bytes}. Falas que não cabem em 64 KB vão para o fim do arquivo (só SCENARIO)."""
    refs, ins = code(file, entry, d)
    spots = {a: (a, b, i) for i in ins for a, b in i.texts}
    for a, b in texts.items():
        if 0 in b:
            raise ValueError(f"{file}#{entry}: cor 0 não pode em roteiro: {b!r}")
        if a not in spots:
            raise ValueError(f"{file}#{entry}: não há texto em {a:#x}")
    talk = sorted((a for a in spots if spots[a][2].op == SPEAK), key=lambda a: -len(texts.get(a, d[a:spots[a][1]])))
    over = len(d) + sum(len(b) - (spots[a][1] - a) for a, b in texts.items()) - 0xFFFF
    far = []
    while over > 0 and file == "SCENARIO.DAT":
        a = talk[len(far)]
        over -= len(texts.get(a, d[a:spots[a][1]])) + 2 - 5
        far.append(a)
    edits = [(a, spots[a][1], b) for a, b in texts.items() if a not in far]
    edits += [(a - 1, spots[a][1] + 1, bytes([FAR, 0, 0, 0, 0])) for a in far]
    out, at = script.relink(d, refs, edits)
    out = bytearray(out)
    for a in far:
        struct.pack_into("<I", out, at(a - 1) + 1, len(out))
        out += texts.get(a, d[a:spots[a][1]]) + b"\0"
    return bytes(out), bool(far)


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
        elif len(b) < limit and 0 not in b:
            d[a:a + limit] = b.ljust(limit, b"\0") if b != cstr(d, a) else d[a:a + limit]
        else:
            raise ValueError(f"{file}#{entry}: {b!r} passa de {limit - 1} bytes")
    return script.relink(bytes(d), table_refs(file, entry, d) if edits else [], edits)[0]


# fala com posição de 32 bits: igual ao comando 0x44 (0x46D330), mas o texto fica em base + u32
FAR_CODE = bytes.fromhex(
    "8B442404 8B5104 8B4808 83400805"  # eax = quadro, edx = base do roteiro, ecx = pc, pc += 5
    "03540A01 52"                      # edx += u32 depois do comando; empilha o texto
    "A1D81E4E00 8B88A03C0000"          # ecx = janela de fala
    "B8809D4700 FFD0 32C0 C20400")     # mostra o texto, devolve al = 0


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
        struct.pack_into("<I", out, FAR_AT - base, base + new_va + len(blob))
        blob += FAR_CODE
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


def build(texts, places):
    """{id: texto} -> {caminho dentro do jogo: bytes} só com os arquivos que mudaram."""
    todo = {}
    for i, s in texts.items():
        b = untag(s)
        for file, entry, at in places[i]:
            key = (file, entry) if file in PACKS else (file, "exe")
            spot = (int(entry[3:]), at) if isinstance(entry, str) and entry.startswith("dlg") else at
            todo.setdefault(key, {})[spot] = b
    out, far = {}, False
    for f in PACKS:
        raw, new = lbdat.read(GAME / "LIB" / f), {}
        for (file, entry), t in todo.items():
            if file == f:
                d = lbdat.unpack(raw[entry])[0]
                if f == "SCENARIO.DAT" or (f, entry) in SCRIPTS:
                    new[entry], used = put_script(f, entry, d, t)
                    far |= used
                else:
                    new[entry] = put_table(f, entry, d, t)
                if new[entry] == d:
                    del new[entry]
        out[f"LIB/{f}"] = write_pack(GAME / "LIB" / f, new)
    for f in EXES:
        out[f] = put_exe((GAME / f).read_bytes(), todo.get((f, "exe"), {}), far and f == EXES[0])
    return out


def insert(texts, dst):
    dst = Path(dst).resolve()
    if dst == GAME or GAME in dst.parents:
        raise SystemExit("a saída não pode ficar dentro de work/game")
    for f, b in build(texts, manifest()["texts"]).items():
        (dst / f).parent.mkdir(parents=True, exist_ok=True)
        (dst / f).write_bytes(b)


def manifest():
    return json.loads((OUT / "manifest.json").read_text("utf-8"))


def sources():
    return {r["id"]: (r["source"], r["notes"]) for f in sorted((OUT / "scenes").glob("*.json")) for r in json.loads(f.read_text("utf-8"))}


def longer(s, notes):
    """Texto de prova: 60% maior, ou o maior que o campo fixo aceita."""
    limit = re.search(r"max_bytes=(\d+)", notes)
    b = plain(s) or "x"
    if limit:
        return "X" * int(limit[1])
    return s + "Texto de prova maior. "[:max(4, len(b.encode("cp932")) * 6 // 10)]


def read_back(files, places, texts):
    """Relê cada lugar pelo caminho que o jogo usa e compara texto e saltos."""
    bad, jumps, reads, fars = [], 0, 0, 0
    script.ARGS[FAR] = "I"
    by = {}
    for i, ps in places.items():
        for f, e, a in ps:
            by.setdefault((f, e), {})[a] = untag(texts[i])
    for f in PACKS:
        old, new = lbdat.read(GAME / "LIB" / f), read_bytes(files[f"LIB/{f}"])
        for (file, e), want in by.items():
            if file != f:
                continue
            a, b = lbdat.unpack(old[e])[0], lbdat.unpack(new[e])[0]
            if f == "SCENARIO.DAT" or (f, e) in SCRIPTS:
                ra, ia = code(f, e, a)
                if f == "SCENARIO.DAT" or e == 36:
                    ib = script.linear(b, min(script.header(b)[1]), script.header(b)[2])
                    rb = script.header(b)[0]
                    if rb and len(rb) + sum(len([1 for _, t in i.refs if t or i.op != 0x89]) for i in ib) != len(ra):
                        bad.append((f, e, "número de ponteiros"))
                    if b[script.header(b)[2]:][:9] != a[script.header(a)[2]:][:9]:
                        bad.append((f, e, "código do mapa"))
                else:
                    ib = script.linear(b, 0, len(b))
                rb, _ = code(f, e, b)
                na, nb = {i.at: k for k, i in enumerate(ia)}, {i.at: k for k, i in enumerate(ib)}
                if len(ia) != len(ib):
                    bad.append((f, e, "número de instruções"))
                    continue
                for (_, x), (_, y) in zip(ra, rb):
                    jumps += 1
                    if na.get(x) != nb.get(y) or x not in na and x and a[x:x + 6] != b[y:y + 6] and x < min(na):
                        bad.append((f, e, f"salto {x:#x} -> {y:#x}"))
                for x, y in zip(ia, ib):
                    if y.op == FAR:
                        fars += 1
                        ts = [cstr(b, y.args[1])]
                    else:
                        ts = [b[p:q] for p, q in y.texts]
                        if x.op != y.op or len(x.texts) != len(ts) or [t for t in x.args if isinstance(t, int)] != [t for t in y.args if isinstance(t, int)]:
                            bad.append((f, e, f"instrução {x.at:#x}"))
                    for (p, _), t in zip(x.texts, ts):
                        reads += 1
                        if t != want.get(p, cstr(a, p)):
                            bad.append((f, e, hex(p), t))
            elif (f, e) in TABLES:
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
        for va, t in by.get((f, "exe"), {}).items():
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
            if [want[n].decode("cp932") if n in want else x[2] for n, x in enumerate(had)] != [x[2] for x in got]:
                bad.append((f, f"dlg{num}", [x[2] for x in got][:3]))
            if [w[x:x + 18] for x in control_starts(w)] != [w2[x:x + 18] for x in control_starts(w2)]:
                bad.append((f, f"dlg{num}", "controles"))
    return bad, jumps, reads, fars


def read_bytes(b):
    tmp = ROOT / "work" / "tmp" / "ed4" / "check.dat"
    tmp.write_bytes(b)
    return lbdat.read(tmp)


def check():
    places, src = manifest()["texts"], sources()
    assert set(places) == set(src), "manifesto e cenas não batem"
    same = build({i: s for i, (s, _) in src.items()}, places)
    diff = [f for f, b in same.items() if b != (GAME / f).read_bytes()]
    print("a) sem mudança:", "FALHOU " + str(diff) if diff else f"{len(same)} arquivos byte a byte iguais")
    texts = {i: longer(s, n) for i, (s, n) in src.items()}
    bad, jumps, reads, fars = read_back(build(texts, places), places, texts)
    print("b) texto maior:", f"FALHOU {len(bad)} {bad[:5]}" if bad else f"{reads} leituras iguais, {jumps} ponteiros na mesma instrução, {fars} falas depois de 64 KB")
    return not diff and not bad


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        sys.exit(not check())
    insert(json.loads(Path(sys.argv[1]).read_text("utf-8")), sys.argv[2])
