"""Sobra: procura japonês em todos os arquivos do ED5, fora do que extract.py já cobre.
Uso: python -X utf8 -I tools/ed5/sweep.py [PASTA ...]   (sem pasta: work/game/ed5)
"""
import re
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from game import GAME, decode, lbdat, load_all  # noqa: E402

RUN = re.compile(rb"(?:[\x81-\x84\x88-\x9f\xe0-\xea][\x40-\x7e\x80-\xfc]|[\xa1-\xdf]|[\x20-\x7e\x01-\x1f])+")
WIDE = re.compile(rb"(?:[\x00-\xff][\x30\x4e-\x9f\xff]|[\x20-\x7e]\0){4,}")


COMMON = re.compile("です|ます|した|して|ない|から|には|では|った|ている|という|ません|だよ|ください|ード|ール|スト|ット|ーン|クト|ング|ック|ータ|ーム|ライ|イト|リー|ター")


def good(s, n):
    """Trecho com cara de frase: kana e kanji seguidos, letras variadas e ao menos uma dupla comum da língua. Imagem e som dão muita coincidência."""
    t = re.sub(r"[^\u3041-\u30fc\u4e00-\u9fff]", "", s)
    return len(t) >= n and len(t) * 2 > len(s) and len(set(t)) * 5 > len(t) * 3 and bool(COMMON.search(t))


def scan(blob, n=5):
    out = []
    for m in RUN.finditer(blob):
        if len(m[0]) >= n:
            try:
                s = decode(m[0])
            except UnicodeDecodeError:
                continue
            if good(s, n):
                out.append((m.start(), "cp932", re.sub(r"[\x00-\x1f]", "/", s)[:80]))
    for m in WIDE.finditer(blob):
        s = m[0].decode("utf-16le", "replace")
        if good(s, n):
            out.append((m.start(), "utf16", s[:80]))
    return out


def one(path):
    path, res = Path(path), []
    try:
        parts = lbdat.read(path)
    except ValueError:
        d = bytearray(path.read_bytes())
        if path.parent == GAME and (o := OBJS.get((path.name, None))):
            for p, t in o.texts.items():
                d[p:t.end] = b"\0" * (t.end - p)
        return [(str(path), None, *h) for h in scan(bytes(d))]
    objs = OBJS if path.parent == GAME else {}
    for i, e in enumerate(parts):
        if not e:
            continue
        try:
            d, end = lbdat.unpack(e)
        except (ValueError, IndexError, __import__("struct").error):
            d, end = e, len(e)
        o = objs.get((path.stem, i))
        if o:
            d = bytearray(d)
            for p, t in o.texts.items():
                d[p:t.end] = b"\0" * (t.end - p)
            d = bytes(d)
        res += [(path.name, i, *h) for h in scan(d)] + [(path.name, f"{i}+sobra", *h) for h in scan(e[end:])]
    return res


OBJS = {}


def init():
    OBJS.update(load_all()[0])


def main():
    roots = [Path(a) for a in sys.argv[1:]] or [GAME]
    files = sorted((f for r in roots for f in r.rglob("*") if f.is_file()), key=lambda f: -f.stat().st_size)
    files = [f for f in files if f.stat().st_size < 1 << 28]  # shortcut: arquivo maior é o ED5_DT11 do disco, lido só na abertura
    with ProcessPoolExecutor(4, initializer=init) as ex:
        for f, res in zip(files, ex.map(one, files)):
            print(f"# {f.relative_to(roots[0]) if f.is_relative_to(roots[0]) else f}: {len(res)}")
            for r in res:
                print("  ", *r[1:])


if __name__ == "__main__":
    main()
