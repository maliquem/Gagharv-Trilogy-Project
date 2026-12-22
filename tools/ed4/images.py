"""Imagens do ED4 em PNG. Três formatos: imagem inteira (u32 largura, u32 altura, RGB555, alfa opcional),
peças de 16x16 com 832 bytes (cada linha: u32 e 16 pontos RGB555; depois 256 de alfa) e peças de mapa com 772 (u32, RGB555, alfa).
Uso: python -X utf8 -I tools/ed4/images.py PACOTE ENTRADA SAIDA.png
"""
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import lbdat  # noqa: E402

LIB = ROOT / "work" / "game" / "ed4" / "LIB"


def rgb(b, alpha=None):
    v = np.frombuffer(b, "<u2").astype(np.uint32)
    c = np.stack([v >> 10 & 31, v >> 5 & 31, v & 31], -1) * 255 // 31
    a = np.frombuffer(alpha, np.uint8) if alpha else np.full(len(v), 255)
    return np.column_stack([c, a]).astype(np.uint8)


def tiles(d, size, cols=16):
    """Peças em sequência -> folha com cols peças por linha."""
    n = len(d) // size
    rows = -(-n // cols)
    out = np.zeros((rows * 16, cols * 16, 4), np.uint8)
    for k in range(n):
        t = d[k * size:(k + 1) * size]
        t = b"".join(t[36 * r + 4:36 * r + 36] for r in range(16)) + t[-256:] if size == 832 else t[4:]
        y, x = k // cols * 16, k % cols * 16
        out[y:y + 16, x:x + 16] = rgb(t[:512], t[-256:]).reshape(16, 16, 4)
    return out


def frames(d):
    """Animação do EFFECT: u32 largura, u32 altura e, por quadro, u32 n, n peças de 512 bytes e um índice u16 por peça da tela. Fim: FFFFFFFF."""
    w, h = struct.unpack_from("<2I", d)
    out, p, cells = [], 8, (w // 16) * (h // 16)
    while (n := struct.unpack_from("<I", d, p)[0]) != 0xFFFFFFFF:
        t = rgb(d[p + 4:p + 4 + 512 * n]).reshape(-1, 16, 16, 4)
        p += 4 + 512 * n
        ix = np.frombuffer(d, "<u2", cells, p)
        p += 2 * cells
        now = out[-1].copy() if out else np.zeros((h, w, 4), np.uint8)
        for k in np.flatnonzero(ix != 0xFFFF):  # FFFF: a peça fica como no quadro anterior
            y, x = k // (w // 16) * 16, k % (w // 16) * 16
            now[y:y + 16, x:x + 16] = t[ix[k]]
        out.append(now)
    assert p + 4 == len(d)
    return out


def decode(d):
    """-> matriz RGBA, ou None se a entrada não é imagem conhecida."""
    if len(d) >= 8:
        w, h = struct.unpack_from("<2I", d)
        if 0 < w <= 4096 and 0 < h <= 8192 and len(d) - 8 in (w * h * 2, w * h * 3):
            out = rgb(d[8:8 + 2 * w * h], d[8 + 2 * w * h:]).reshape(h, w, 4)
            if len(d) - 8 == w * h * 3:  # aqui o alfa vai de 0 a 32; nas peças, de 0 a 255 (o exe reduz a 32 ao carregar, 0x41C530)
                out[..., 3] = np.minimum(out[..., 3].astype(np.uint16) * 255 // 32, 255)
            return out
    if len(d) % 832 == 0 and len(d) >= 832:
        return tiles(d, 832)
    if len(d) // 772 >= 256 and len(d) % 772 in (0, 16):
        return tiles(d, 772)
    return None


def load(pack, entry):
    return decode(lbdat.unpack(lbdat.read(LIB / f"{pack}.DAT")[entry])[0])


if __name__ == "__main__":
    im = load(sys.argv[1], int(sys.argv[2]))
    if im is None:
        sys.exit("entrada não é imagem conhecida")
    Image.fromarray(im).save(sys.argv[3])
