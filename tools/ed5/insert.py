"""Regrava o texto do ED5 numa pasta de saída, só os arquivos que mudaram.
Uso: python -X utf8 -I tools/ed5/insert.py TEXTOS.json PASTA     {"id": "texto"}
     python -X utf8 -I tools/ed5/insert.py --check               provas: volta igual, texto maior volta igual e saltos no lugar
"""
import json
import struct
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from game import GAME, PACKS, ROOT, XP, Exe, join, lbdat, load_all, load_entry, pages, raw, show  # noqa: E402

MANIFEST = ROOT / "traducao" / "ed5" / "extracted" / "manifest.json"
WORK = 0x40000  # memória de leitura do motor, entrada comprimida (exe 0x42AD69)
# Memória do roteiro no exe: mapa até F000, batalha, sobra e biblioteca de 4000 num bloco só de 17000. Passam a 64 KB cada, o teto dos endereços u16.
# Depois, os textos de DT09 7 (itens e lojas) e 8 (magias), alocados à parte.
ROOM = {0x42ADAB: (0x17000, 0x34000), 0x47B206: (0xF000, 0x10000), 0x47B24B: (0x12000, 0x23000), 0x47B250: (0x13000, 0x24000),
        0x42AE78: (0xA000, 0x10000), 0x42AEA1: (0x4000, 0x10000)}
OLD_ROOM = {"mapa": 0xF000, "batalha": 0x3000, "lib": 0x4000, 7: 0xA000, 8: 0x4000}


def limit(pack, i, obj):
    return OLD_ROOM.get(obj.kind if pack != "ED5_DT09" else i)


def entries(b):
    """Entradas de um pacote já na memória: [bytes] e posições. Mesma regra de lbdat.read, que só lê arquivo."""
    n = struct.unpack_from("<I", b, 8)[0]
    pos = struct.unpack_from(f"<{n + 1}I", b, 16)
    parts, end = [], len(b)
    for p in reversed(pos):
        parts.append(b[p:end] if p else b"")
        end = p or end
    return parts[:0:-1], pos


def write_pack(old, new):
    """Pacote com entradas trocadas {número: dados}; o resto fica com os bytes de antes, inclusive o que sobra depois do bloco."""
    parts, pos = entries(old)
    n = len(parts)
    out = bytearray(old[:20 + 4 * n])
    for i, e in enumerate(parts):
        if pos[i]:
            struct.pack_into("<I", out, 16 + 4 * i, len(out))
            if i in new:
                e = lbdat.pack(new[i]) + e[lbdat.unpack(e)[1]:]
                if len(e) > WORK:
                    raise ValueError(f"entrada {i} com {len(e)} bytes, o motor lê até {WORK}")
            out += e
    if pos[n]:
        struct.pack_into("<I", out, 16 + 4 * n, len(out))
    return bytes(out)


def apply(texts, objs, ids):
    """{id: texto} -> {(arquivo, entrada): {posição: bytes}}, só o que é diferente do original."""
    edits = defaultdict(lambda: defaultdict(dict))
    for id_, text in texts.items():
        for pack, i, p, page in ids[id_]:
            obj = objs[pack, i]
            exe = isinstance(obj, Exe)
            now = obj.show(p) if exe else show(*pages(obj.d[p:obj.texts[p].end])[page])
            if text != now:
                try:
                    b = edits[pack, i][p][page] = obj.raw(text) if exe else raw(text)
                    if obj.texts[p].op in (0x3B, 0x6F, 0x85) and b"\1" in b:
                        raise ValueError("{N} separa opções aqui, não pode no texto")
                    if b"\2" in b and not exe:
                        raise ValueError("{02} separa páginas, não pode no texto")
                except (ValueError, UnicodeEncodeError) as x:
                    raise ValueError(f"{id_}: {x}") from None
    return {k: {p: join(objs[k].text(p) if isinstance(objs[k], Exe) else objs[k].d[p:objs[k].texts[p].end], pgs) for p, pgs in v.items()} for k, v in edits.items()}


def build(edits, objs):
    """-> {arquivo: bytes} dos que mudaram, {(arquivo, entrada): dados}."""
    done = {k: objs[k].build(v) for k, v in edits.items()}
    files = {}
    big = [k for k, d in done.items() if k[1] is not None and len(d) > (limit(*k, objs[k]) or 0xFFFF)]
    if big:
        exe = bytearray(done.get((XP, None), objs[XP, None].d))
        for p, (old, new) in ROOM.items():
            if struct.unpack_from("<I", exe, p - Exe.BASE)[0] != old:
                raise ValueError(f"exe diferente do esperado em {p:06x}")
            struct.pack_into("<I", exe, p - Exe.BASE, new)
        done[XP, None] = bytes(exe)
    for pack in PACKS:
        new = {i: d for (q, i), d in done.items() if q == pack}
        if new:
            files[f"{pack}.DAT"] = write_pack((GAME / f"{pack}.DAT").read_bytes(), new)
    files |= {q: d for (q, i), d in done.items() if i is None}
    return files, done, big


def check():
    objs, packs = load_all()
    man = json.loads(MANIFEST.read_text(encoding="utf-8"))
    ids = man["ids"]
    base = {i: r for f in (MANIFEST.parent / "scenes").glob("*.json") for r in json.loads(f.read_text(encoding="utf-8")) for i in [r["id"]]}
    assert base.keys() == ids.keys()
    # a) sem mudança: nada a trocar, e regravar tudo com os próprios bytes devolve os arquivos
    assert not apply({i: r["source"] for i, r in base.items()}, objs, ids)
    for pack in PACKS:
        old = (GAME / f"{pack}.DAT").read_bytes()
        assert write_pack(old, {}) == old and entries(old)[0] == packs[pack], pack
        for (q, i), o in objs.items():
            if q == pack:
                assert o.build({p: o.d[p:t.end] for p, t in o.texts.items()}) == o.d, (q, i)
    for name in ("Ed5_xp.exe", "Ed5_cfg.exe"):
        o = objs[name, None]
        assert o.build({p: o.text(p) for p in o.texts}) == o.d == (GAME / name).read_bytes()
    print("a) texto original: todos os arquivos iguais byte a byte;", len(ids), "linhas")
    # b) texto maior em inglês de teste, relido com o mesmo extrator. A caixa de 12 bytes dos monstros não cresce.
    def longer(i, r):
        if "max_bytes=12 " in r["notes"] + " ":
            return ("Mob " + i[-3:])[:12]
        if "max_bytes=2 " in r["notes"] or "max_bytes=35 " in r["notes"]:
            return r["source"]
        if "opção de escolha" in r["notes"] or "legenda na tela" in r["notes"]:
            return r["source"] + " The sea (テスト)"
        return r["source"] + " The sea keeps {N}its song (テスト)." if "file=Ed5" not in r["notes"] else r["source"] + " longer"
    test = {i: longer(i, r) for i, r in base.items()}
    edits = apply(test, objs, ids)
    files, done, big = build(edits, objs)
    n = refs = 0
    for (pack, i), d in done.items():
        o = objs[pack, i]
        if i is None:
            got = o.reread(d)
            for p, b in edits.get((pack, i), {}).items():
                assert got[p] == b, (pack, hex(p))
                n += 1
            continue
        again = load_entry(pack, i, d)
        a, b = sorted(o.texts), sorted(again.texts)
        assert len(a) == len(b), (pack, i)
        move = dict(zip(a, b))
        for p in edits[pack, i]:
            q = move[p]
            assert again.d[q:again.texts[q].end] == edits[pack, i][p] or i == 30, (pack, i, hex(p))
            n += 1
        if hasattr(o, "ops"):
            x, y = sorted(o.ops), sorted(again.ops)
            assert [o.ops[v] for v in x] == [again.ops[v] for v in y], (pack, i)
            move |= dict(zip(x, y))
        if hasattr(o, "refs") and i != 30:
            u, v = sorted(o.refs), sorted(again.refs)
            assert len(u) == len(v)
            first = a[0] if a else len(o.d)
            for s, t in zip(u, v):
                old, new = o.refs[s], again.refs[t]
                # antes do primeiro texto nada anda; depois, tem de ser o mesmo comando ou texto
                assert (new == move[old]) if old in move else (new == old if old < first else not old), (pack, i, hex(s), hex(old), hex(new))
                refs += 1
    for pack in PACKS:
        fresh = entries(files[f"{pack}.DAT"])[0]
        for i, e in enumerate(fresh):
            if (pack, i) in done:
                assert lbdat.unpack(e)[0] == done[pack, i]
            else:
                assert e == packs[pack][i], (pack, i)
    print(f"b) texto maior: {n} textos relidos iguais, {refs} endereços no mesmo comando ou texto; {len(big)} entradas passaram da memória original e pediram o aumento no exe")


def main():
    if sys.argv[1:] == ["--check"]:
        return check()
    texts, out = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8")), Path(sys.argv[2]).resolve()
    if out == GAME.resolve() or GAME.resolve() in out.parents:
        raise SystemExit("a saída não pode ser a cópia do jogo")
    objs, _ = load_all()
    ids = json.loads(MANIFEST.read_text(encoding="utf-8"))["ids"]
    files, _, big = build(apply(texts, objs, ids), objs)
    out.mkdir(parents=True, exist_ok=True)
    for name, d in files.items():
        (out / name).write_bytes(d)
        print(name, len(d))
    if big:
        print("memória do roteiro aumentada no exe por causa de:", *(f"{p}/{i}" for p, i in big))


if __name__ == "__main__":
    main()
