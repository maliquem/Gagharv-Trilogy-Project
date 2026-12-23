"""Imagens do ED4 em PNG, e a volta (tools/imagens.py). Três formatos: imagem inteira (u32 largura, u32 altura, RGB555, alfa opcional),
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
import imagens  # noqa: E402
import lbdat  # noqa: E402

GAME = ROOT / "work" / "game" / "ed4"
LIB = GAME / "LIB"
# o que está em work/img/ed4; CHR em duas metades lado a lado, EFFECT 17 só o trecho com o desenho
LISTA = {f"{p}_{n:04}": (f"LIB/{p}.DAT", (f"LIB/{p}.DAT", n)) for p, ns in (
    ("SYSTEM", [0, 3, 4, 6]), ("EFFECT", [14, 17, 44]), ("CHR", [434, 544, 645, 660, 808, 809, 810]),
    ("BATTLE", [380, 563, 778]), ("MAP", [58, 59, 490])) for n in ns}
EXTRAS = {}
HALVES = {("LIB/CHR.DAT", n) for n in (544, 645, 808, 809, 810)}
CROP = {("LIB/EFFECT.DAT", 17): slice(560, 650)}
# narração e títulos: o jogo só desenha as peças que a tabela de quadros (outra entrada do CHR) lista -> docs/formatos/ed4.md
JANELAS = {("LIB/CHR.DAT", n): t for n, t in ((544, 554), (645, 695), (660, 710), (808, 818), (809, 819), (810, 820))}
TITULOS = ((3, 12, 7), (18, 29, 37), (36, 43, 73), (52, 59, 105))  # CHR 660: primeiro e último quadro de cada título e o que tirar de 2*quadro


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


def places(d):
    """Onde está cada ponto de decode(d): posição da cor, do alfa (-1 = sem) e o valor que vale 255 no alfa."""
    w, h = struct.unpack_from("<2I", d)
    if 0 < w <= 4096 and 0 < h <= 8192 and len(d) - 8 in (w * h * 2, w * h * 3):
        n = np.arange(w * h).reshape(h, w)
        return 8 + 2 * n, 8 + 2 * w * h + n if len(d) - 8 == w * h * 3 else np.full((h, w), -1), 32
    size = 832 if len(d) % 832 == 0 else 772
    one = 4 + 36 * (np.arange(256) // 16) + 2 * (np.arange(256) % 16) if size == 832 else 4 + 2 * np.arange(256)
    n = len(d) // size
    color, alpha = np.full((2, -(-n // 16) * 16, 256), -1)
    for k in range(n):
        y, x = k // 16 * 16, k % 16 * 16
        color[y:y + 16, x:x + 16] = (k * size + one).reshape(16, 16)
        alpha[y:y + 16, x:x + 16] = ((k + 1) * size - 256 + np.arange(256)).reshape(16, 16)
    return color, alpha, 255


def vagas(tab, key):
    """Tabela de quadros (8 u16 por quadro: 2 colunas de 4 peças, de baixo para cima) -> ({posição na tabela: peça que cabe ali},
    [(y do alto, y de baixo) de cada linha de texto])."""
    q = np.frombuffer(tab, "<u2").reshape(-1, 8).astype(int)
    out, linhas = {}, []
    if key[1] == 660:
        for k, (a, z, c) in enumerate(TITULOS):
            for f in range(a, z + 1):
                for j in (j for j in range(8) if j % 4 < 3 and 0 <= 2 * f + j // 4 - c < 16):
                    out[8 * f + j] = (3 * k + 2 - j % 4) * 16 + 2 * f + j // 4 - c
            linhas.append((48 * k, 48 * k + 48))
        return out, linhas
    for g in range(len(q) // 16):
        usados = [(f, j) for f in range(16 * g, 16 * g + 16) for j in range(8) if q[f, j] != 0xFFFF]
        if not usados:
            continue
        baixo, h = {(q[f, j] % 512) // 16 + j % 4 for f, j in usados}, max(j % 4 for _, j in usados) + 1
        assert len(baixo) == 1, (key, g, baixo)
        b = baixo.pop()
        for f in range(16 * g, 16 * g + 16):
            for j in (j for j in range(8) if j % 4 < h):
                out[8 * f + j] = (b - j % 4) * 16 + (f % 8) * 2 + j // 4 + 512 * (f % 16 // 8)
        linhas.append((16 * (b - h + 1), 16 * (b + 1)))
    return out, linhas


def blocos(data, key):
    """[(y do alto, y de baixo)] de cada janela de texto da imagem."""
    return [(int(a), int(z)) for a, z in vagas(lbdat.unpack(imagens.entradas(data)[JANELAS[key]])[0], key)[1]]


def alarga(data, key, old, new):
    """Põe na tabela de quadros as peças que o desenho novo passou a usar; erro se algo desenhado ficar fora das janelas."""
    t = JANELAS[key]
    e = imagens.entradas(data)[t]
    d, end = lbdat.unpack(e)
    tab = np.frombuffer(d, "<u2").copy()
    lugares, _ = vagas(d, key)
    a, b = (np.frombuffer(x, np.uint8).reshape(-1, 832) for x in (old, new))
    cheia = b[:, -256:].any(1)
    if key[1] == 645:  # fundo preto opaco: peça toda preta não é desenho
        cheia &= (b[:, :576].reshape(-1, 16, 36)[..., 4:] & np.tile((255, 127), 16).astype(np.uint8)).any((1, 2))
    mudou = set(np.flatnonzero((a != b).any(1) & cheia).tolist())
    if fora := sorted(mudou - set(lugares.values()) - set(tab[tab != 0xFFFF].tolist())):
        raise ValueError(f"CHR {key[1]}: desenho fora da janela nas peças {fora[:8]} ({len(fora)})")
    for i, peca in lugares.items():
        if peca in mudou:
            tab[i] = peca
    if (tab.tobytes()) == d:
        return data
    return imagens.troca(data, t, lbdat.squeeze(tab.tobytes()) + e[end:])


def view(a, key):
    """Matriz de decode -> como o PNG de work/img a mostra."""
    if key in HALVES:
        return np.hstack(np.split(a, 2))
    return a[CROP[key]] if key in CROP else a


def ver(data, key):
    return view(decode(lbdat.unpack(imagens.entradas(data)[key[1]])[0]), key)


def mascaras(old, out):
    """Cada linha da peça de 832 começa por um u32 que o jogo segue ao desenhar: bit 15-i = ponto i vazio, bit 31 = linha com
    meio-tom. Refaz o das linhas cujo alfa mudou; sem isto o desenho novo sai cortado onde o original era vazio."""
    antes = np.frombuffer(old, np.uint8).reshape(-1, 832)[:, -256:].reshape(-1, 16, 16)
    depois = np.frombuffer(out, np.uint8).reshape(-1, 832)[:, -256:].reshape(-1, 16, 16)
    for k, r in np.argwhere((antes != depois).any(-1)):
        linha = depois[k, r]
        bits = sum(1 << 15 - i for i in range(16) if linha[i] == 0)
        struct.pack_into("<I", out, int(k) * 832 + 36 * int(r), bits | (0x80000000 if ((linha > 0) & (linha < 255)).any() else 0))


def area(data, key, m):
    """Onde o --check pinta o retângulo: na narração, dentro da primeira janela (o topo da folha não é desenhado)."""
    if key not in JANELAS or key[1] == 660:
        return m
    return np.roll(m, blocos(data, key)[0][0], 0)


def poe(data, key, new, tudo):
    e = imagens.entradas(data)[key[1]]
    d, end = lbdat.unpack(e)
    name = next(x for x, (_, k) in LISTA.items() if k == key)
    old = view(decode(d), key)
    if new.shape != old.shape:
        raise ValueError(f"{name}: o PNG tem de ter {old.shape[1]}x{old.shape[0]}")
    m = (new != old).any(-1)
    out = bytearray(d)
    if m.any():
        color, alpha, top = places(d)
        color, alpha = view(color, key)[m], view(alpha, key)[m]
        if (color < 0).any():
            raise ValueError(f"{name}: pintou onde não há peça")
        want, a = new[m].astype(np.uint32), np.frombuffer(out, np.uint8)
        v = (want[:, :3] * 31 + 127) // 255
        v = v[:, 0] << 10 | v[:, 1] << 5 | v[:, 2] | (a[color + 1] & 0x80).astype(np.uint32) << 8
        # só troca a cor de quem mudou de cor: mudar o alfa não mexe nos bytes dela
        paint = (want[:, :3] != old[m][:, :3]).any(-1)
        a[color[paint]], a[color[paint] + 1] = v[paint] & 255, v[paint] >> 8
        a[alpha[alpha >= 0]] = (want[alpha >= 0, 3] * top + 127) // 255
        if top == 255 and len(d) % 832 == 0:
            mascaras(d, out)
        err = np.abs(view(decode(bytes(out)), key)[m].astype(int) - want.astype(int)).max(-1)
        if err.any():
            print(f"aviso: {name}: {int((err > 0).sum())} pontos arredondados (cor de 15 bits, alfa), maior erro {err.max()}")
    if not tudo and out == d:
        return data
    novo = imagens.troca(data, key[1], lbdat.squeeze(bytes(out)) + e[end:])
    return alarga(novo, key, d, bytes(out)) if key in JANELAS else novo


def load(pack, entry):
    return decode(lbdat.unpack(lbdat.read(LIB / f"{pack}.DAT")[entry])[0])


if __name__ == "__main__":
    im = load(sys.argv[1], int(sys.argv[2]))
    if im is None:
        sys.exit("entrada não é imagem conhecida")
    Image.fromarray(im).save(sys.argv[3])
