"""Filmes do IV sem levar o vídeo: o arquivo com o inglês que a DLL desenha por cima do filme original (runtime/ed4/src/movie_words.h).

py -X utf8 tools/legenda_filme.py SAIDA.ovl      ED4OP1: os 10 textos, com a fonte e os lugares de tools/desenha_filme.py
py -X utf8 tools/legenda_filme.py SAIDA.ovl B    ED4OP2: o logotipo na versão A, B ou C
Precisa do ffmpeg. O texto japonês fica parado na tela: basta marcar os pontos dele uma vez, e a DLL os enche com a cor em volta a cada quadro.
"""
import struct
import subprocess
import sys
import zlib
from pathlib import Path

import numpy as np

import desenha_filme as filme
from desenha_logo import dilata

H, W, FPS = filme.H, filme.W, filme.FPS
# quadros em que cada texto japonês começa a surgir, borrado, e em que fica nítido; o QUANDO de desenha_filme.py começa com ele já legível
SURGE = [(1678, 1712), (1974, 2022), (2264, 2319), (2646, 2684), (3060, 3121), (3500, 3544), (3954, 3986), (4146, 4189), (4367, 4429), (4632, 4703)]


def quadros(nome, a, z):
    b = subprocess.run(["ffmpeg", "-v", "error", "-i", str(filme.LIB / nome), "-vf", f"trim=start_frame={a}:end_frame={z}", "-fps_mode", "passthrough",
                        "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE, check=True).stdout
    q = np.frombuffer(b, np.uint8).reshape(-1, H, W, 3)
    assert len(q) == z - a, (nome, a, z, len(q))
    return q


def parte(a, z, surge, some, furo, cobre, tinta):
    """furo: bool (H, W). cobre e tinta: 0 a 1 e 0 a 255, (H, W, 1 ou 3). Na força toda o ponto fica: o que havia * (1 - cobre) + tinta."""
    cobre, tinta = np.uint8(cobre * 255 + .5), np.uint8(tinta + .5)
    ys, xs = np.nonzero(furo | cobre.any(-1) | tinta.any(-1))
    y, x, h, w = ys.min(), xs.min(), np.ptp(ys) + 1, np.ptp(xs) + 1
    r = np.s_[y:y + h, x:x + w]
    b = struct.pack("<10H", a, z, surge, some, x, y, w, h, cobre.shape[-1], 0) + b"".join(np.uint8(p[r]).tobytes() for p in (furo, cobre, tinta))
    print(f"quadros {a} a {z}: {w}x{h} em {x},{y}, furo de {furo.sum()} pontos; {len(b) / 1e3:.0f} KB, comprimido {len(zlib.compress(b, 9)) / 1e3:.1f} KB")
    return b


def op1():
    for (surge, nitido), (a, z, caixa, letra, sombra) in zip(SURGE, filme.textos(), strict=True):
        a, z = round(a * FPS), round(z * FPS)
        assert surge < a < z
        furo = np.zeros((H, W), bool)
        if a >= filme.PRETO * FPS:
            furo[caixa] = True                           # em volta é preto
        else:
            vezes = np.zeros((H, W), int)                # os traços da pintura andam; os do texto ficam
            for q in quadros("ED4OP1.avi", a, z):
                limpo = q.copy()
                filme.limpa(limpo, caixa, False)
                vezes += (limpo != q).any(-1)
            furo = vezes > (z - a) / 2
        yield parte(surge, z, nitido - surge, 24, furo, 1 - (1 - sombra * .7) * (1 - letra), 245 * letra)   # as contas de op1() em desenha_filme.py


def op2(versao):
    guarda = {}
    filme.troca_quadros = lambda nome, saida, quadro: guarda.update(zip(quadro.__code__.co_freevars, (c.cell_contents for c in quadro.__closure__)))
    filme.op2(None, versao)                              # só para ficar com o logotipo que ele monta, em fundo 250
    cobre = 1 - np.minimum(guarda["logo"], 250) / 250
    vermelho = lambda q: q[..., 0].astype(int) - q[..., 1] > 30
    a, anel, livre, z = 558, 620, 646, 684               # de anel a livre, o anel que passa entorta as letras
    q = quadros("ED4OP2.avi", a, z)
    ref = q[615 - a].astype(int)
    furo = ref.min(-1) < 238
    furo[:, :2] = furo[:, -4:] = False                   # a borda preta do filme
    torto = furo | np.any([vermelho(f) for f in q[anel - a:livre - a]], 0)
    furo, torto = dilata(furo, 3).copy(), dilata(torto, 5).copy()
    sub = np.s_[221:262, 167:425]                        # o subtítulo latino do original fica
    furo[sub] = torto[sub] = dilata(vermelho(ref), 1)[sub]
    nada = np.zeros((H, W, 3))
    yield parte(a, anel, 27, 0, furo, cobre, nada)
    yield parte(anel, livre, 0, 0, torto, cobre, nada)
    yield parte(livre, z, 0, 18, furo, cobre, nada)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    nome, partes = ("ED4OP2.avi", op2(sys.argv[2].upper())) if sys.argv[2:] else ("ED4OP1.avi", op1())
    partes = list(partes)
    b = struct.pack("<8sI2HI", b"GAGWORD1", (filme.LIB / nome).stat().st_size, W, H, len(partes)) + b"".join(partes)
    Path(sys.argv[1]).write_bytes(b)
    print(f"{sys.argv[1]}: {len(b) / 1e6:.2f} MB, comprimido {len(zlib.compress(b, 9)) / 1e3:.0f} KB")
