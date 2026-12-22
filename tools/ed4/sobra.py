"""Prova c do ED4: japonês (CP932 e UTF-16) que ficou fora da extração, em todos os arquivos de work/game/ed4.
Uso: python -X utf8 -I tools/ed4/sobra.py
"""
import re
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from extract import EXES, GAME, TABLES, cstr, exe_strings, header, lbdat, rich, sections, u32  # noqa: E402
from insert import manifest  # noqa: E402

RUN = re.compile(rb"(?:\x82[\x9f-\xf1]|\x83[\x40-\x96]|\x81[\x40-\x5b\x69-\x7a]|[\x88-\x9f][\x40-\x7e\x80-\xfc]|[\xe0-\xea][\x40-\x7e\x80-\xfc]){2,}")
WIDE = re.compile("[\u3041-\u3093\u30a1-\u30f6\u30fc\u3001\u3002\u4e00-\u9fff]{4,}")
KANA = re.compile("[\u3041-\u3093\u30a1-\u30f6]")
EDGE = 1 << 16  # som e vídeo: só começo e fim, onde ficam os blocos de informação
TEXTY = {("SYSTEM.DAT", n) for n in (32, 33, 34, 36, 40, 43)} | {("BATTLE.DAT", n) for n in (3, 361, 366)}


def odd(s, small):
    """Parece texto? Em imagem e som o mesmo par se repete; em entrada de texto basta um par de kana."""
    if small:
        return len(KANA.findall(s)) > 1
    return len(s) >= 5 and len(set(s)) >= 5 and len(re.findall("[\u3041-\u3093]", s)) >= 3 and len(re.findall("[のはがをにでとたてしいる]", s)) >= 2


def scan(name, entry, d, done):
    small = name == "SCENARIO.DAT" or (name, entry) in TEXTY
    out = []
    for m in RUN.finditer(d):
        s = m[0].decode("cp932", "replace")
        if odd(s, small) and not any(a <= m.start() < b for a, b in done):
            out.append((name, entry, hex(m.start()), "cp932", s[:40]))
    for off in (0, 1):
        for m in WIDE.finditer(d[off:off + (len(d) - off) // 2 * 2].decode("utf-16-le", "replace")):
            if odd(m[0], False):
                out.append((name, entry, hex(off + 2 * m.start()), "utf-16", m[0][:40]))
    return out


def look(job):
    """Um arquivo solto, ou a fatia k de 8 das entradas de um pacote."""
    p, k = job
    if p.suffix != ".DAT":
        with p.open("rb") as f:
            d = f.read(EDGE if p.suffix.lower() in (".wav", ".avi") else -1)
            if p.stat().st_size > EDGE and p.suffix.lower() in (".wav", ".avi"):
                f.seek(-EDGE, 2)
                d += f.read()
        name = p.relative_to(GAME).as_posix()
        done = []
        if name in EXES:
            base, data = u32(d, u32(d, 60) + 52), next(x for x in sections(d) if x[0] == b".data")
            done = [(va - base - data[1] + data[3], va - base - data[1] + data[3] + len(b)) for va, (b, _) in exe_strings(d).items()]
        return scan(name, None, d, done)
    places = {}
    for ps in manifest()["texts"].values():
        for f, e, a in ps:
            if f == p.name:
                places.setdefault(e, []).append(a)
    out = []
    for i, e in list(enumerate(lbdat.read(p)))[k::8]:
        try:
            d = lbdat.unpack(e)[0] if e else b""
        except (ValueError, IndexError, struct.error):
            d = e
        read = rich if (p.name, i) in TABLES else cstr
        if p.name == "SCENARIO.DAT" and d:  # tabela de nomes dos atores no fim: o jogo só lê o código do mapa
            d = d[:header(d)[2]]
        out += scan(p.name, i, d, [(a - 1, a + len(read(d, a)) + 1) for a in places.get(i, [])])
    return out


if __name__ == "__main__":
    jobs = [(p, k) for p in sorted(GAME.rglob("*")) if p.is_file() for k in range(8 if p.suffix == ".DAT" else 1)]
    with ProcessPoolExecutor(4) as ex:
        found = [x for r in ex.map(look, jobs, chunksize=1) for x in r]
    groups = {}
    for x in found:
        groups.setdefault((x[0], x[1] if x[0] != "SCENARIO.DAT" else "todas", x[3]), []).append(x)
    print(len(found), "trechos fora")
    for k, v in groups.items():
        print(*k, len(v), [(a, s) for _, _, a, _, s in v[:6]])
