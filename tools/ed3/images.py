"""Imagens do ED3: exporta em PNG as que têm texto e as grava de volta (tools/imagens.py). Formato em docs/formatos/ed3.md.
Uso: python -X utf8 -I tools/ed3/images.py [PASTA] [--quadros]     --quadros: também os quadros da abertura
"""
import io
import struct
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ed3fmt as F  # noqa: E402
import imagens  # noqa: E402

DST = F.ROOT / "work" / "img" / "ed3"
# (pacote, entrada, paleta no mesmo pacote): a paleta foi escolhida olhando o resultado, não lida do código
PICS = [
    (13, 212, 5), (13, 224, 5), (13, 236, 5), (13, 248, 5), (13, 260, 5), (13, 290, 8), (13, 310, 7), (13, 355, 8), (13, 487, 10), (13, 564, 12), (13, 641, 14), (13, 1093, 37), (13, 1094, 38),
    (14, 27, 0), (14, 40, 0), (14, 52, 0), (14, 81, 0), (14, 118, 2), (14, 132, 2), (14, 146, 2), (14, 160, 2), (14, 174, 2),
    (14, 317, 2), (14, 575, 12), (14, 593, 12), (14, 637, 12), (14, 649, 12),
]
CHAPTERS = [(0, 93, 99, 100), (1, 105, 108, 109), (2, 105, 106, 107), (3, 100, 101, 102), (4, 119, 120, 121),
            (5, 113, 114, 115), (6, 102, 103, 104)]   # mapa, peças, combinações


@lru_cache(None)
def pack(k):
    return F.lbdat.read(F.pack_path(F.GAME, k))


@lru_cache(None)
def entry(k, n):
    return F.lbdat.unpack(pack(k)[n])[0]


def palette(d):
    """1024 bytes, R G B e um byte de marca por cor."""
    return np.frombuffer(d[:1024], np.uint8).reshape(256, 4)[:, :3]


def picture(d, pal, at=0):
    """u32 largura, u32 altura e um byte por ponto."""
    w, h = struct.unpack_from("<2I", d, at)
    return Image.fromarray(pal[np.frombuffer(d, np.uint8, w * h, at + 8).reshape(h, w)])


def compose(mp, tiles, combos):
    """Mapa de 128 colunas: u16 >> 6 = peça (< 256) ou combinação de até 12 peças empilhadas."""
    cells = np.frombuffer(mp, "<u2").reshape(-1, 128) >> 6
    t = np.frombuffer(tiles[:65536], np.uint8).reshape(256, 16, 16)
    m = np.frombuffer(combos, np.uint8).reshape(-1, 16)
    out = np.zeros((cells.shape[0] * 16, 2048), np.uint8)
    for y, x in np.ndindex(cells.shape):
        v = int(cells[y, x])
        for n in [v] if v < 256 else m[(v - 256) % len(m)][:12]:
            if n:
                o = out[y * 16:y * 16 + 16, x * 16:x * 16 + 16]
                o[t[n] > 0] = t[n][t[n] > 0]
    return out


GAME = F.GAME
# quadros que aparecem e somem (abertura no DT13, narração do final no DT14): (pacote, primeiro, último, paleta). Exporta só com --quadros
QUADROS = [(13, 202, 274, 5), (13, 276, 299, 8), (13, 300, 324, 7), (13, 325, 355, 8), (14, 15, 64, 0), (14, 106, 175, 2), (14, 558, 593, 12)]
NAMES = {f"DT{k:02}_{n:04}": (f"ED3_DT{k:02}.DAT", ("pic", n, p, k)) for k, n, p in PICS}
LISTA = NAMES | {f"DT{k:02}_{a:04}_mapa": (f"ED3_DT{k:02}.DAT", ("mapa", a, b, c)) for k, a, b, c in CHAPTERS}
LISTA |= {"DT15_0009": ("ED3_DT15.DAT", ("cru", 9, 10)), "falcom": ("falcom.bmp", ("bmp", None))}
LISTA |= {f"DT21_{n:04}": ("ED3_DT21.DAT", ("bmp", n)) for n in range(3)}
EXTRAS = {f"DT{k:02}_{n:04}": (f"ED3_DT{k:02}.DAT", ("pic", n, p, k)) for k, a, z, p in QUADROS for n in range(a, z + 1) if f"DT{k:02}_{n:04}" not in NAMES}
# shortcut: cinza, a paleta das peças dos mapas não foi achada; trocar quando for
GRAY = np.repeat((np.maximum(np.arange(256) - 32, 0) * 5 % 256)[:, None], 3, 1).astype(np.uint8)


def fontes(mp, tiles, combos):
    """Como compose, mas no recorte exportado e dando o byte das peças que aparece em cada ponto (-1 = nenhum)."""
    cells = np.frombuffer(mp, "<u2").reshape(-1, 128) >> 6
    t = np.frombuffer(tiles[:65536], np.uint8).reshape(256, 16, 16)
    at = np.arange(65536).reshape(256, 16, 16)
    m = np.frombuffer(combos, np.uint8).reshape(-1, 16)
    out = np.full((cells.shape[0] * 16, 2048), -1)
    for y, x in np.ndindex(cells.shape):
        v = int(cells[y, x])
        for n in [v] if v < 256 else m[(v - 256) % len(m)][:12]:
            if n:
                out[y * 16:y * 16 + 16, x * 16:x * 16 + 16][t[n] > 0] = at[n][t[n] > 0]
    return out[640:1280, 1024:2048]


def abre(data, key):
    """-> (bytes onde ficam os pontos, posição de cada ponto, paleta, função que devolve o arquivo com os bytes novos)."""
    kind = key[0]
    if kind == "bmp":
        n = key[1]
        b = data if n is None else imagens.entradas(data)[n]   # DT21: bitmap sem compressão
        return (bytearray(b), *imagens.bmp(b), lambda x: x if n is None else imagens.troca(data, n, x))
    es = imagens.entradas(data)
    one = lambda n: F.lbdat.unpack(es[n])[0]
    n = key[2] if kind == "mapa" else key[1]
    d, end = F.lbdat.unpack(es[n])

    def close(x):
        return imagens.troca(data, n, F.lbdat.squeeze(x) + es[n][end:])
    if kind == "mapa":
        return bytearray(d), fontes(one(key[1]), d, one(key[3])), GRAY, close
    if kind == "cru":
        return bytearray(d), np.arange(768 * 512).reshape(512, 768), palette(one(key[2])), close
    w, h = struct.unpack_from("<2I", d)
    pal = palette(entry(key[3], key[2]))
    return bytearray(d), 8 + np.arange(w * h).reshape(h, w), pal, close


def ver(data, key):
    return imagens.cores(*abre(data, key)[:3])


def poe(data, key, new, tudo):
    buf, src, pal, close = abre(data, key)
    old = bytes(buf)
    name = next(n for n, (_, k) in (LISTA | EXTRAS).items() if k == key)
    imagens.pinta(buf, src, pal, new, name)
    return close(bytes(buf)) if tudo or bytes(buf) != old else data


def area(data, key, m):
    """Marca de prova num mapa: num trecho desenhado, e em todo lugar onde as mesmas peças aparecem."""
    if key[0] != "mapa":
        return m
    src = abre(data, key)[1]
    y, x = np.argwhere(src[320:] >= 0)[0] + (320, 0)
    part = src[y:y + 8, x:x + 8]
    return np.isin(src, part[part >= 0])


if __name__ == "__main__":
    quadros = "--quadros" in sys.argv
    args = [a for a in sys.argv[1:] if a != "--quadros"]
    dst = Path(args[0]) if args else DST
    dst.mkdir(parents=True, exist_ok=True)
    for k, n, p in PICS:
        picture(entry(k, n), palette(entry(k, p))).save(dst / f"DT{k:02}_{n:04}.png")
    for name, (_, (_, n, p, k)) in EXTRAS.items() if quadros else ():
        picture(entry(k, n), palette(entry(k, p))).save(dst / f"{name}.png")
    for k, a, b, c in CHAPTERS:
        Image.fromarray(GRAY[compose(entry(k, a), entry(k, b), entry(k, c))]).crop((1024, 640, 2048, 1280)).save(dst / f"DT{k:02}_{a:04}_mapa.png")
    Image.fromarray(palette(entry(15, 10))[np.frombuffer(entry(15, 9), np.uint8).reshape(512, 768)]).save(dst / "DT15_0009.png")
    for n in range(3):
        Image.open(io.BytesIO(pack(21)[n])).save(dst / f"DT21_{n:04}.png")
    Image.open(F.GAME / "falcom.bmp").save(dst / "falcom.png")
    print(len(list(dst.glob("*.png"))), "imagens em", dst)
