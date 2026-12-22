"""Imagens do ED3: exporta em PNG as que têm texto. Formato em docs/formatos/ed3.md.
Uso: python -X utf8 -I tools/ed3/images.py [PASTA]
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


if __name__ == "__main__":
    dst = Path(sys.argv[1]) if len(sys.argv) > 1 else DST
    dst.mkdir(parents=True, exist_ok=True)
    for k, n, p in PICS:
        picture(entry(k, n), palette(entry(k, p))).save(dst / f"DT{k:02}_{n:04}.png")
    # shortcut: cinza, a paleta das peças dos mapas não foi achada; trocar quando o desenho em inglês for feito
    gray = np.repeat((np.maximum(np.arange(256) - 32, 0) * 5 % 256)[:, None], 3, 1).astype(np.uint8)
    for k, a, b, c in CHAPTERS:
        Image.fromarray(gray[compose(entry(k, a), entry(k, b), entry(k, c))]).crop((1024, 640, 2048, 1280)).save(dst / f"DT{k:02}_{a:04}_mapa.png")
    Image.fromarray(palette(entry(15, 10))[np.frombuffer(entry(15, 9), np.uint8).reshape(512, 768)]).save(dst / "DT15_0009.png")
    for n in range(3):
        Image.open(io.BytesIO(pack(21)[n])).save(dst / f"DT21_{n:04}.png")
    Image.open(F.GAME / "falcom.bmp").save(dst / "falcom.png")
    print(len(list(dst.glob("*.png"))), "imagens em", dst)
