"""Grava traduções do ED3 numa pasta de saída; a cópia do jogo só é lida.
Uso: python -X utf8 -I tools/ed3/insert.py TEXTOS SAÍDA   TEXTOS = .json {id: texto} ou pasta com vários
     python -X utf8 -I tools/ed3/insert.py --check        provas: ida e volta igual, e texto longo
"""
import json
import re
import shutil
import struct
import sys
from functools import lru_cache
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ed3fmt as F  # noqa: E402
import extract as X  # noqa: E402

COLS = 48   # colunas de 8 px da caixa de fala
# Área de roteiros na memória: endereço do número no executável, valor original, valor novo.
# Mapa 0x2000 -> 0x8000, batalha 0x800 -> 0x4000, 4 aliados 0x100 -> 0x400 cada, itens 0x1000 -> 0x3000.
GROW = [
    (0x41FEF9, 0x3AC6EE, 0x3AC6EE + 0xC400), (0x41FF12, 0x3AC6EE, 0x3AC6EE + 0xC400), (0x420021, 0x3C00, 0x10000),
    (0x438AFD, 0x2000, 0x8000), (0x438B42, 0x800, 0x4000), (0x438B54, 0x100, 0x400), (0x438B65, 0x200, 0x800),
    (0x438B6B, 0x300, 0xC00), (0x438B70, 0x400, 0x1000),
]
ROOM = {"mapa": 0x8000, "batalha": 0x4000, "direto": 0x4000, "descricoes": 0x1000, "rotulos": 0x1000}


def room(fid, kind):
    return 0x3000 if fid == 0xC004 else 0x400 if 0xC006 <= fid < 0xC014 else ROOM[kind]


def patch_exe(b, edits):
    """edits: {endereço: bytes novos}. Os textos vão para uma seção nova e os ponteiros passam a apontar para ela."""
    b = bytearray(b)
    for a, old, new in GROW:
        if struct.unpack_from("<I", b, a - F.BASE)[0] != old:
            raise ValueError(f"executável diferente do esperado em {a:06X}")
        struct.pack_into("<I", b, a - F.BASE, new)
    if not edits:
        return bytes(b)
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    n = struct.unpack_from("<H", b, pe + 6)[0]
    head = pe + 24 + struct.unpack_from("<H", b, pe + 20)[0] + 40 * n
    size = struct.unpack_from("<I", b, pe + 80)[0]
    if any(b[head:head + 40]) or len(b) % 0x1000 or size % 0x1000:
        raise ValueError("sem lugar para a seção nova")
    data = bytearray()
    for a, _, refs in F.exe_strings(bytes(b)):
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


def insert(new, out, game=F.GAME):
    """new: {id: texto}. -> avisos. Levanta ValueError se algo não couber."""
    out = Path(out).resolve()
    if out == Path(game).resolve() or Path(game).resolve() in out.parents:
        raise ValueError("a saída não pode ser a cópia do jogo")
    scenes, manifest = X.extract(game)
    lines = {x["id"]: x for s in scenes.values() for x in s}
    errors, warns, edits = [f"{i}: id desconhecido" for i in new if i not in lines], [], {}
    for i, text in new.items():
        if i not in lines or text == lines[i]["source"]:
            continue
        m = manifest[i]
        try:
            raw = F.to_bytes(text)
        except (ValueError, UnicodeEncodeError) as x:
            errors.append(f"{i}: {x}")
            continue
        size = len(raw.split(b"\1")[0]) if m["cat"] == "mapa" else len(raw)
        if m["max_bytes"] and size > m["max_bytes"]:
            errors.append(f"{i}: {size} bytes, cabem {m['max_bytes']}")
        if m["cat"] in ("dialogo", "cutscene"):
            rows = re.sub(r"\{\w+\}", "", text.replace("{N}", "\n")).split("\n")
            if len(rows) > (3 if "speaker" in lines[i] else 4) or any(len(r.encode("cp932")) > COLS for r in rows):
                warns.append(f"{i}: passa da caixa ({len(rows)} linhas, maior com {max(map(len, rows))})")
        if re.findall(r"%[^%a-zA-Z]*[a-zA-Z]", text) != re.findall(r"%[^%a-zA-Z]*[a-zA-Z]", lines[i]["source"]):
            errors.append(f"{i}: os formatos % mudaram")
        for file, n, a, z in m["places"]:
            edits.setdefault(file, {}).setdefault(n, {})[a] = (z, raw)
    todo = []
    for file, byentry in edits.items():
        if file == "Ed3_win.exe":
            continue
        k = int(file[6:8])
        es = F.lbdat.read(Path(game) / file)
        for n, ed in byentry.items():
            b = F.lbdat.unpack(es[n])[0]
            kind = F.kind_of(b, k << 12 | n)
            carry(F.units(b, kind), ed)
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
        F.write_pack(out / file, (Path(game) / file).read_bytes(), es)
    exe = (Path(game) / "Ed3_win.exe").read_bytes()
    texts = {a: raw for a, (_, raw) in edits.get("Ed3_win.exe", {}).get(0, {}).items()}
    (out / "Ed3_win.exe").write_bytes(patch_exe(exe, texts) if edits else exe)
    return warns


def shape(b, kind):
    """O que não pode mudar: comandos em ordem e o alvo de cada ponteiro, contado em comandos e não em bytes."""
    ins, ptrs, spans = F.walk(b, kind)
    marks = sorted({*ins, *(s for s, _, _ in spans), *(e for _, e, _ in spans)})
    at = {p: i for i, p in enumerate(marks)}
    skip = "ptmquSD"
    code = [(at[p], i.op, [v for k, _, v in i.args if k not in skip]) for p, i in sorted(ins.items())]
    return code, [(k, at.get(F.u16(b, p), F.u16(b, p) if not 0 < F.u16(b, p) < len(b) else "perdido")) for p, k in sorted(ptrs.items())]


def long_text(i, x, m):
    """Texto de teste com o dobro do tamanho em ASCII, mantendo códigos e formatos."""
    keep = re.findall(r"\{\w+\}|%[^%a-zA-Z]*[a-zA-Z]", x["source"])
    if m["max_bytes"]:
        t = f"T{i[-3:]}" + "".join(k for k in keep if m["cat"] != "mapa" or k == "{N}")
        return t + "x" * max(0, m["max_bytes"] - len(F.to_bytes(t))) if not keep else t
    body = f"[{i}] " + "Long test line, " * 40
    n = len(F.to_bytes(x["source"])) * 3 // 2 + 8
    return "".join(keep) + body[:n]


def check_same(lines, base):
    names = [*(f"ED3_DT{k:02}.DAT" for k in range(22)), "Ed3_win.exe"]
    # a) sem mudança: arquivos iguais; e o caminho que regrava também devolve os mesmos bytes
    insert({i: x["source"] for i, x in lines.items()}, base / "igual")
    for f in names:
        assert (base / "igual" / f).read_bytes() == (F.GAME / f).read_bytes(), f
    scripts = 0
    for k in [*range(9), 12]:
        es = F.lbdat.read(F.pack_path(F.GAME, k))
        F.write_pack(base / "igual" / "x.dat", F.pack_path(F.GAME, k).read_bytes(), es)
        assert (base / "igual" / "x.dat").read_bytes() == F.pack_path(F.GAME, k).read_bytes()
        for n, e in enumerate(es):
            b = F.lbdat.unpack(e)[0] if e else b""
            kind = F.kind_of(b, k << 12 | n)
            if kind:
                scripts += 1
                assert F.rebuild(b, kind, {u.start: (u.end, u.raw) for u in F.units(b, kind)}) == b, (k, n)
    print(f"a) {len(names)} arquivos iguais byte a byte; {scripts} roteiros regravados iguais")


def check_long(lines, manifest, base):
    # b) texto longo em tudo: relê igual, comandos e alvos iguais
    read = lru_cache(None)(F.lbdat.read)
    new = {i: long_text(i, x, manifest[i]) for i, x in lines.items()}
    insert(new, base / "longo")
    got = {}
    for r in X.collect(base / "longo"):
        got.setdefault((r[0], r[1]), []).append(r[5])
    want = {}
    for i, m in manifest.items():
        for file, n, a, _ in m["places"]:
            want.setdefault((file, n), []).append((a, new[i]))
    biggest = 0
    for (file, n), ts in want.items():
        if file.endswith("exe"):
            old, now = ((p / file).read_bytes() for p in (F.GAME, base / "longo"))
            text, seen = dict(ts), 0
            for a, _, refs in F.exe_strings(old):
                for r in refs if a in text else []:
                    t = a - F.BASE if a in F.FIXED else struct.unpack_from("<I", now, r - F.BASE)[0] - F.BASE - 0xCF000 + len(old)
                    assert now[t:now.index(0, t)] == F.to_bytes(text[a]), hex(a)
                    seen += 1
            keep = {r + i for a, _, refs in F.exe_strings(old) if a in text for r in refs for i in range(4)}
            keep |= {a + i for a, n in F.FIXED.items() for i in range(n)}
            keep |= {a + i for a, _, _ in GROW for i in range(4)} | {i + F.BASE for i in range(0xE0, 0x2A0)}
            assert not [i for i in range(len(old)) if old[i] != now[i] and i + F.BASE not in keep]
            continue
        assert sorted(t for _, t in ts) == sorted(got[file, n]), (file, n)
        k = int(file[6:8])
        old, now = (F.lbdat.unpack(read(p / file)[n])[0] for p in (F.GAME, base / "longo"))
        kind = F.kind_of(old, k << 12 | n)
        assert [t for _, t in sorted(ts)] == [u.text for u in F.units(now, kind)], (file, n)
        a, b = shape(old, kind), shape(now, kind)
        assert a == b and not any(t == "perdido" for _, t in b[1]), (file, n)
        biggest = max(biggest, len(now))
    print(f"   executável: {len(text)} textos, {seen} ponteiros, nenhum outro byte mudou")
    print(f"b) {len(new)} textos longos relidos iguais, {len(want) - 1} roteiros com os mesmos comandos e alvos; maior: {biggest} bytes")


def check(parts):
    base = F.ROOT / "work" / "tmp" / "ed3"
    scenes, manifest = X.extract()
    lines = {x["id"]: x for s in scenes.values() for x in s}
    if "a" in parts:
        check_same(lines, base)
    if "b" in parts:
        check_long(lines, manifest, base)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--check"]:   # "--check a" e "--check b" podem rodar ao mesmo tempo
        check(sys.argv[2:] or "ab")
    elif len(sys.argv) == 3:
        src = Path(sys.argv[1])
        texts = {}
        for p in sorted(src.glob("*.json")) if src.is_dir() else [src]:
            texts.update(json.loads(p.read_text("utf-8")))
        for w in insert(texts, sys.argv[2]):
            print("aviso:", w)
    else:
        sys.exit(__doc__)
