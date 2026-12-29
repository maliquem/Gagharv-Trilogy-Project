"""Filmes do IV sem levar o vídeo: o arquivo com o inglês que a DLL desenha por cima do filme original (runtime/ed4/src/movie_words.h).

py -X utf8 tools/legenda_filme.py SAIDA.ovl      ED4OP1: os 10 textos, com a fonte, os lugares e os tempos de tools/desenha_filme.py
py -X utf8 tools/legenda_filme.py SAIDA.ovl B    ED4OP2: o logotipo na versão A, B ou C
Precisa do ffmpeg. O texto japonês fica parado na tela: basta marcar os pontos dele uma vez, e a DLL os enche com a cor em volta a cada quadro.
No ED4OP2 um anel e pássaros passam por cima do logotipo: o que há sob ele é refeito aqui e vai no arquivo, em tamanho menor.
"""
import struct
import subprocess
import sys
import zlib
from pathlib import Path

import numpy as np

import desenha_filme as filme
from desenha_filme import borra, enche, quadros
from desenha_logo import dilata

H, W = filme.H, filme.W
PASSO = 3                                                # de quantos em quantos pontos vai o fundo refeito, onde há movimento
BRANCO = 252                                             # o cartão do ED4OP2
MAX_OVL = 16 << 20                                       # teto de leitura em runtime/ed4/src/movie.cpp (16 MB)


def parte(a, z, surge, some, furo, cobre, tinta, passo=0, fundos=(), origem=(0, 0)):
    """fundos: com passo, quadros (H, W, 3) ou recortes a partir de `origem=(y0, x0)`. furo: bool (H, W). cobre e tinta: 0 a 1 e 0 a 255, (H, W, 1 ou 3)."""
    cobre, tinta = np.uint8(cobre * 255 + .5), np.uint8(tinta + .5)
    ys, xs = np.nonzero(furo | cobre.any(-1) | tinta.any(-1))
    y, x, h, w = ys.min(), xs.min(), np.ptp(ys) + 1, np.ptp(xs) + 1
    r = np.s_[y:y + h, x:x + w]
    if passo:
        gy, gx = (np.minimum(o + passo * np.arange((n - 1) // passo + 2), lim - 1) for o, n, lim in ((y, h, H), (x, w, W)))
        furo_r = furo[r]
        ativo = np.zeros((len(gy), len(gx)), bool)
        fy, fx = np.nonzero(furo_r)
        if len(fy):
            iy, ix = fy // passo, fx // passo
            ativo[iy, ix] = ativo[iy, ix + 1] = ativo[iy + 1, ix] = ativo[iy + 1, ix + 1] = True
        oy, ox = origem
        fundos_b = []
        for f in fundos:
            fh, fw = f.shape[:2]
            ry = np.clip(gy - oy, 0, fh - 1)
            rx = np.clip(gx - ox, 0, fw - 1)
            grade = np.uint8(np.clip(f[np.ix_(ry, rx)] + (.5 if np.issubdtype(f.dtype, np.floating) else 0), 0, 255))
            fundos_b.append(np.where(ativo[..., None], grade, np.uint8(0)).tobytes())
        assert len(fundos_b) == z - a
        fundos = fundos_b
    b = struct.pack("<10H", a, z, surge, some, x, y, w, h, cobre.shape[-1], passo) + furo[r].tobytes() + b"".join(fundos) + cobre[r].tobytes() + tinta[r].tobytes()
    print(f"quadros {a} a {z}: {w}x{h} em {x},{y}, furo de {furo.sum()} pontos; {len(b) / 1e3:.0f} KB, comprimido {len(zlib.compress(b, 9)) / 1e3:.1f} KB")
    return b


def _faixas_horizontais(furo):
    """Separa as linhas de texto horizontais de `furo` em faixas independentes (evita guardar vãos vazios entre linhas)."""
    tem = furo.any(axis=1)
    ys = np.flatnonzero(tem)
    if not len(ys):
        return []
    cortes = np.flatnonzero(np.diff(ys) > 1) + 1
    out = []
    for bloco in np.split(ys, cortes):
        m = np.zeros_like(furo)
        m[bloco[0]:bloco[-1] + 1] = furo[bloco[0]:bloco[-1] + 1]
        out.append(m)
    return out


def op1(passo=PASSO):
    tudo = list(filme.textos())
    zero1 = np.zeros((H, W, 1), np.float32)
    sem_furo = np.zeros((H, W), bool)
    limpos = list(filme.op1_limpos())

    def monta(passos):
        partes = []
        for idx, ((surge, some, (y0, y1, x0, x1), furo, caixas), (_, nitido, _, _, letra, sombra)) in enumerate(zip(limpos, tudo)):
            p = passos[idx] if isinstance(passos, (tuple, list)) else passos
            for faixa in _faixas_horizontais(furo):
                partes.append(parte(surge, some, 0, 0, faixa, zero1, zero1, p, caixas, origem=(y0, x0)))
            partes.append(parte(surge, some, nitido - surge, 24, sem_furo, 1 - (1 - sombra * .7) * (1 - letra), 245 * letra))
        for surge, nitido, some, caixa, letra, sombra in tudo[len(filme.PLANOS_OP1):]:
            furo = np.zeros((H, W), bool)
            furo[caixa] = True
            partes.append(parte(surge, some, nitido - surge, 24, furo, 1 - (1 - sombra * .7) * (1 - letra), 245 * letra))
        return partes

    for candidatos in (passo, (4, 4, 4, 4, 4, 2), (4, 4, 4, 4, 4, 3), passo + 1):
        partes = monta(candidatos)
        if 20 + sum(map(len, partes)) <= MAX_OVL:
            break
    yield from partes


def enche_anel(cor, sabe, giros=720):
    """O mesmo, andando em círculo em volta do meio da tela, de onde os anéis saem."""
    cy, cx = H // 2, W // 2
    yy, xx = np.mgrid[:H, :W]
    raio, volta = np.maximum(np.hypot(yy - cy, xx - cx), 3), (np.arctan2(yy - cy, xx - cx) / (2 * np.pi) + .5) * giros
    r, ang = np.arange(int(raio.max()) + 2)[:, None], (np.arange(giros) / giros - .5) * 2 * np.pi
    y, x = np.round(cy + r * np.sin(ang)).astype(int), np.round(cx + r * np.cos(ang)).astype(int)
    dentro = (y >= 0) & (y < H) & (x >= 0) & (x < W)
    y, x = y.clip(0, H - 1), x.clip(0, W - 1)
    v, w = cor[y, x], (sabe[y, x] & dentro).astype(np.float32)
    soma = lambda a, k: np.fft.irfft(np.fft.rfft(a, axis=1) * (k if a.ndim == 2 else k[:, None]), giros, 1)
    out, falta = np.zeros_like(v), np.ones_like(w)
    for s in (4, 10, 25, 60, 120):
        k = np.fft.rfft(np.fft.ifftshift(np.exp(-.5 * ((np.arange(giros) - giros // 2) / s) ** 2)))
        n = soma(w, k)
        m = soma(v * w[..., None], k) / np.maximum(n, 1e-4)[..., None]
        c = np.clip(n / s * 1.5, 0, 1) * falta
        out += m * c[..., None]
        falta -= c
    out += enche(cor, sabe.astype(np.float32))[y, x] * falta[..., None]     # perto do meio não há círculo com ponto conhecido
    r0, a0 = raio.astype(int), volta.astype(int)
    fr, fa = (raio - r0)[..., None], (volta - a0)[..., None]
    p = lambda i, j: out[r0 + i, (a0 + j) % giros]
    return (p(0, 0) * (1 - fa) + p(0, 1) * fa) * (1 - fr) + (p(1, 0) * (1 - fa) + p(1, 1) * fa) * fr


def empurra(ref, o):
    """ref com os pontos onde o anel os pôs no quadro o: para fora ou para dentro, o mesmo tanto em cada círculo em volta do meio da tela."""
    yy, xx = np.mgrid[:H, :W] - np.array([H // 2, W // 2])[:, None, None]
    raio = np.maximum(np.hypot(yy, xx), 1)
    r, tanto = raio.astype(int), np.arange(-6, 6.5, .5)

    def puxa(d):
        y, x = np.clip(H // 2 + yy * (1 + d / raio), 0, H - 1.001), np.clip(W // 2 + xx * (1 + d / raio), 0, W - 1.001)
        i, j = y.astype(int), x.astype(int)
        fy, fx = (y - i)[..., None], (x - j)[..., None]
        return np.float32((ref[i, j] * (1 - fx) + ref[i, j + 1] * fx) * (1 - fy) + (ref[i + 1, j] * (1 - fx) + ref[i + 1, j + 1] * fx) * fy)
    erro = lambda d: np.bincount(r.ravel(), (np.minimum(np.abs(puxa(d) - o).sum(-1), 120) + abs(d) * .05).ravel())      # na dúvida, parado
    nove = lambda v: np.convolve(np.pad(v, 4, "edge"), np.ones(9), "valid")
    return puxa((nove(tanto[np.argmin([nove(erro(d)) for d in tanto], 0)]) / 9)[r])


def op2(versao):
    guarda = {}
    filme.troca_quadros = lambda nome, saida, quadro: guarda.update(zip(quadro.__code__.co_freevars, (c.cell_contents for c in quadro.__closure__)))
    filme.op2(None, versao)                              # só para ficar com o logotipo que ele monta, em fundo 250
    cobre, nada = 1 - np.minimum(guarda["logo"], 250) / 250, np.zeros((H, W, 3))
    vermelho = lambda q: q[..., 0].astype(int) - q[..., 1]
    a, texto, anel, livre, quieto, z = 558, 602, 628, 654, 662, 684     # subtítulo; de anel a livre os anéis entortam as letras, até quieto só as pontas; depois de livre passam os pássaros
    q = quadros("ED4OP2.avi", a, z)
    ref = np.median(q[622 - a:anel - a], 0).astype(np.float32)          # o logotipo parado e o subtítulo já preto
    sub, borda = np.zeros((2, H, W), bool)
    sub[222:264, 167:424] = True                         # onde fica o subtítulo latino do original, que não se mexe
    borda[:, :2] = borda[:, -2:] = True                  # a borda preta do filme
    logo = np.median(q[588 - a:595 - a], 0).min(-1) < 240               # ainda sem o subtítulo
    legenda = dilata(sub & (ref.min(-1) < 225) & ~logo, 1)
    inteiro = dilata(logo & ~borda, 3) & ~borda
    furo = inteiro & ~legenda
    solto = np.any([vermelho(f) > 30 for f in q[anel - a:livre - a]], 0)
    escuro = np.any([f.min(-1) < 90 for f in q[anel - a:livre - a]], 0)
    largo = dilata(furo, 2) & ~legenda & ~borda
    torto = furo | (dilata((solto | escuro) & ~sub & ~borda, 4) & ~sub | dilata(solto, 2) & ~legenda) & ~borda

    def fundo(n):
        o = q[n - a].astype(np.float32)
        letras = dilata(sub & (o.min(-1) < 215), 3)
        if n < livre:
            sabe = ~(inteiro if n < texto else furo if n < anel else furo | dilata(((vermelho(o) > 30) | (o.min(-1) < 90)) & ~sub, 4)) & ~letras & ~borda
            return enche(o, sabe.astype(np.float32)) if n < anel else enche_anel(o, sabe)
        # o que passa deixa ver uma parte k da letra: no vermelho, k sai da distância entre dois canais; na sombra, dos pontos ao lado
        letra = empurra(ref, o) if n < quieto else ref
        dif = letra[..., 0] - letra[..., 1]
        certo = ~dilata(dif <= 70, 1)                    # sem a beirada, que o vídeo borra
        k = np.clip(vermelho(o) / np.maximum(dif, 1), 0, 1)
        k = np.where(certo, k, enche(k[..., None], certo.astype(np.float32))[..., 0])
        perto, miolo = dilata(certo, 4), ~dilata(dif <= 70, 3)
        certo &= miolo | (enche(k[..., None], miolo.astype(np.float32))[..., 0] < .85)      # a beirada só vale onde algo passa por cima dela
        cor = np.where(largo[..., None], o + k[..., None] * (BRANCO - letra), o).clip(0, 255)
        peso = np.where(largo, np.where(certo, 1, np.where(perto, .05, 0)), ~letras & ~borda)
        return enche(cor, peso.astype(np.float32))
    for de, ate, surge, some, marca, passo in ((a, texto, 27, 0, inteiro, 8), (texto, anel, 0, 0, furo, 8), (anel, livre, 0, 0, torto, PASSO), (livre, z, 0, 18, largo, PASSO)):
        yield parte(de, ate, surge, some, marca, cobre, nada, passo, [borra(fundo(n), 1).clip(0, 255) for n in range(de, ate)])


def verifica(b, nome):
    """Confere o contrato binário de runtime/ed4/src/movie_words.h e o teto de 16 MB em movie.cpp."""
    assert len(b) <= MAX_OVL, f"{nome}: {len(b)} bytes passa do teto de {MAX_OVL} bytes em movie.cpp"
    mark, vbytes, w, h, count = struct.unpack_from("<8sI2HI", b, 0)
    assert mark == b"GAGWORD1" and (w, h) == (W, H), (mark, w, h)
    assert vbytes == (filme.LIB / nome).stat().st_size, (vbytes, nome)
    at = 20
    for i in range(count):
        first, last, _, _, x, y, pw, ph, ch, step = struct.unpack_from("<10H", b, at)
        at += 20
        assert first < last and pw > 0 and ph > 0 and x + pw <= W and y + ph <= H and ch in (1, 3), i
        pts = pw * ph
        g = (last - first) * ((pw - 1) // step + 2) * ((ph - 1) // step + 2) * 3 if step else 0
        at += pts + g + pts * ch * 2
        assert at <= len(b), i
    assert at == len(b), (at, len(b))
    return count


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    if sys.argv[1:] and sys.argv[1] == "--check":
        p = Path(sys.argv[2])
        nome = "ED4OP2.avi" if "OP2" in p.name.upper() else "ED4OP1.avi"
        n = verifica(p.read_bytes(), nome)
        print(f"{p}: ok ({n} partes, {p.stat().st_size / 1e6:.2f} MB <= 16 MB)")
        sys.exit(0)
    nome, partes = ("ED4OP2.avi", op2(sys.argv[2].upper())) if sys.argv[2:] else ("ED4OP1.avi", op1())
    partes = list(partes)
    b = struct.pack("<8sI2HI", b"GAGWORD1", (filme.LIB / nome).stat().st_size, W, H, len(partes)) + b"".join(partes)
    verifica(b, nome)
    Path(sys.argv[1]).write_bytes(b)
    print(f"{sys.argv[1]}: {len(b) / 1e6:.2f} MB, comprimido {len(zlib.compress(b, 9)) / 1e3:.0f} KB")
