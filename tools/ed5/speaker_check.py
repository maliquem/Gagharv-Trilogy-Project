"""Confere quem fala: python -X utf8 -I tools/ed5/speaker_check.py [VOLTAS]
Executa cada rotina com sorteio nos desvios, guardando a janela como o motor (0x6B9898, bit 2), e compara com as cenas gravadas.
"""
import json
import random
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from extract import FACES, OUT  # noqa: E402
from game import XP, Exe, load_all, show  # noqa: E402


def play(objs, maps, faces, m, start, rng, seen):
    """Um passeio só, com pilha de chamadas. seen: {(entrada, posição do texto): nomes vistos na caixa}."""
    i, p, name, stack = m, start, "", []
    for _ in range(3000):
        s = objs["ED5_DT00", i]
        d, op, end = s.d, s.ops[p], s.ends[p]
        to = [struct.unpack_from("<H", d, q)[0] for q in range(p + 1, end) if q in s.refs]
        if op == 0x0F:
            text = d[p + 1:end - 1]
            seen.setdefault((i, p + 1), set()).add("" if text[:1] == b"\4" or "{NEW}" in show(text.split(b"\2")[0]) else name)
            name = "" if "{NEW}" in show(text) else name
        elif op == 0x12:
            name = maps[m][d[p + 1] + 1]
        elif op == 0x13:
            name = faces[d[p + 1]]
        elif op == 0x15:
            name = show(d[p + 1:end - 1])
        elif op in (0x10, 0x2B):
            name = ""
        if op == 0:
            if not stack:
                return
            i, p = stack.pop()
        elif op == 1:
            p = rng.choice([end, to[0]])
        elif op in (2, 3):
            p = rng.choice(to)
        elif op in (7, 0x0E, 0x21) and to[0] and len(stack) < 50:
            stack.append((i, end))
            p = to[0]
        elif op == 0x5F and ("ED5_DT00", s.u16(p + 1)) in objs and len(stack) < 50:
            stack.append((i, end))
            i, p = s.u16(p + 1), 0
        else:
            p = end


def main():
    turns = int(sys.argv[1]) if len(sys.argv) > 1 else 40
    objs, _ = load_all()
    xp = objs[XP, None].d
    at = [struct.unpack_from("<I", xp, FACES - Exe.BASE + 4 * k)[0] - Exe.BASE for k in range(22)]
    faces = [show(xp[a:xp.index(0, a)]) for a in at]
    maps = {i: [show(s.d[p:t.end]).replace("DUMMY", "") for p, t in sorted(s.texts.items()) if t.op == 0x12]
            for (pack, i), s in objs.items() if pack == "ED5_DT00" and s.kind == "mapa"}
    seen, rng, starts = {}, random.Random(5), {}
    for m in maps:
        s = objs["ED5_DT00", m]
        n = s.u16(0x12)
        roots = {s.u16(o) for o in (6, 0xA, 0xC, 0xE)} | {s.u16(s.u16(t) + 2 * k) for t in (0x14, 0x16) for k in range(n)}
        roots |= {s.u16(s.u16(0x18) + 18 * k + 16) for k in range(s.u16(0x1A))}
        starts[m] = sorted(roots & s.ops.keys())

    def turn(which, times):
        for m in which:
            for a in starts[m]:
                for _ in range(times):
                    play(objs, maps, faces, m, a, rng, seen)

    turn(maps, turns)
    ids = json.loads((OUT / "manifest.json").read_text(encoding="utf-8"))["ids"]
    want = {}  # (entrada, posição): (id, nomes gravados, dentro de um "se")
    for f in (OUT / "scenes").glob("c*.json"):
        for r in json.loads(f.read_text(encoding="utf-8")):
            doubt = re.search(r"(?:falante incerto:|a caixa mostra o nome) ([^|]+)", r["notes"])
            for _, i, p, page in ids[r["id"]]:
                if not page:
                    want[i, p] = r["id"], set(doubt[1].strip().split("/")) if doubt else {r.get("speaker", "")}, "| se " in r["notes"]
    bare = lambda: [k for k in want if seen.get(k) == {""} != want[k][1]]  # tem falante gravado e só saiu sem nome: insistir
    for _ in range(20):
        if not (left := {i for i, _ in bare()} & maps.keys()):
            break
        turn(left, 100)
    done = [k for k in want if k in seen]
    bad = bare() + [k for k in done if seen[k] - {""} - want[k][1]]
    print(f"{len(done)} de {len(want)} falas executadas ({sum(want[k][2] for k in done)} dentro de um 'se'), {len(bad)} com outro falante;",
          sum(len(seen[k]) > 1 and "" in seen[k] for k in done), "também saem com a caixa sem nome")
    for k in bad:
        print(want[k], sorted(seen[k]))
    if bad:
        sys.exit(1)


if __name__ == "__main__":
    main()
