"""Filmes do IV: no ED4OP1, o inglês do TSV no lugar dos 10 textos queimados; no ED4OP2, o logotipo.

py -X utf8 tools/desenha_filme.py SAIDA.avi      ED4OP1 (precisa do ffmpeg; o som é copiado)
py -X utf8 tools/desenha_filme.py SAIDA.avi B    ED4OP2 com o logotipo na versão A, B ou C
"""
import csv
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

from desenha_logo import JOGOS, VERSOES, dilata, espalha, letras

ROOT = Path(__file__).resolve().parent.parent
LIB = ROOT / "work" / "game" / "ed4" / "LIB"
W, H, FPS = 544, 320, 30                  # 30 de verdade: o r_frame_rate do arquivo diz 60
# segundos em que cada texto está na tela, medidos quadro a quadro (mesma ordem do TSV)
QUANDO = [(56.8, 64.3), (67.2, 74.7), (77.7, 85), (89, 100), (103.7, 114.5), (117.7, 128.2), (133.2, 137.5), (140, 145.5), (147.2, 153), (156.2, 164)]
PRETO = 133                                              # daqui em diante o fundo é preto: apagar é pintar


def textos():
    with (ROOT / "traducao" / "ed4" / "imagens.tsv").open(encoding="utf-8") as f:
        rows = [r for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE) if r["imagem"].startswith("LIB/ED4OP1")]
    assert len(rows) == len(QUANDO)
    fonte = ImageFont.truetype("C:/Windows/Fonts/pala.ttf", 17)
    for (a, z), r in zip(QUANDO, rows):
        x, y, w, h = (int(r[k]) for k in ("x", "y", "largura", "altura"))
        linhas = r["inglês"].split("{N}")
        cov = Image.new("L", (W, H))
        d = ImageDraw.Draw(cov)
        for i, s in enumerate(linhas):
            assert fonte.getlength(s) <= W - 8, s
            d.text((W / 2, y + h / 2 + (i - (len(linhas) - 1) / 2) * 22), s, 255, fonte, anchor="mm")
        sombra = np.asarray(cov.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(1)), np.float32)[..., None] / 255
        caixa = np.s_[max(y - 14, 0):y + h + 14, max(x - 24, 0):x + w + 24]
        yield a, z, caixa, np.asarray(cov, np.float32)[..., None] / 255, sombra


def limpa(q, caixa, preto):
    if preto:
        q[caixa] = 0
        return
    a = q[caixa]
    g = Image.fromarray(a).convert("L")
    fino = np.asarray(g, np.int16) - np.asarray(g.filter(ImageFilter.MinFilter(5)).filter(ImageFilter.MaxFilter(5)), np.int16)
    m = dilata(np.pad((fino > 28) & (np.asarray(g) > 110), 4), 2)[4:-4, 4:-4]   # a margem impede a volta pela borda oposta
    if m.any():
        p = np.pad(a, ((8, 8), (8, 8), (0, 0)), "edge")   # espalha() dá a volta pela borda oposta
        a[m] = np.uint8(espalha(p, ~np.pad(m, 8, "edge")) + .5)[8:-8, 8:-8][m]


def troca_quadros(nome, saida, quadro):
    """Recodifica o filme: quadro(t, rgb) devolve o quadro novo, ou None para deixar como está."""
    filme = LIB / nome
    le = subprocess.Popen(["ffmpeg", "-v", "error", "-i", str(filme), "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE)
    grava = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-",
                              "-i", str(filme), "-map", "0:v", "-map", "1:a", "-c:v", "mpeg1video", "-q:v", "2", "-qmin", "1",
                              "-c:a", "copy", "-f", "mpeg", str(saida)], stdin=subprocess.PIPE)
    n = 0
    while len(b := le.stdout.read(W * H * 3)) == W * H * 3:
        novo = quadro(n / FPS, np.frombuffer(b, np.uint8).reshape(H, W, 3))
        grava.stdin.write(b if novo is None else np.uint8(novo + .5).tobytes())
        n += 1
    grava.stdin.close()
    assert grava.wait() == 0 and le.wait() == 0 and n > 3000, n
    print(n, "quadros em", saida)


def op1(saida):
    tudo = list(textos())

    def quadro(t, orig):
        for a, z, caixa, cov, sombra in tudo:
            if a <= t < z:
                q = orig.copy()
                limpa(q, caixa, a >= PRETO)
                forca = min(1, (t - a) / .8, (z - t) / .8)
                out = q * (1 - sombra * forca * .7)
                return out + (245 - out) * cov * forca
    troca_quadros("ED4OP1.avi", saida, quadro)


def op2(saida, versao):
    """O logotipo aparece em cartão branco de 18,7 s a 22,7 s; o anel e o pássaro do original passam por cima dele."""
    ref = subprocess.run(["ffmpeg", "-v", "error", "-ss", "20.5", "-i", str(LIB / "ED4OP2.avi"), "-frames:v", "1", "-f", "rawvideo",
                          "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE, check=True).stdout
    ref = np.frombuffer(ref, np.uint8).reshape(H, W, 3).astype(np.float32)
    miolo = (ref[..., 0] - ref[..., 1] > 60)
    miolo[212:] = False
    # a cor vem das letras japonesas, borrada para o brilho delas não virar manchas nas latinas
    cor = np.asarray(Image.fromarray(np.uint8(espalha(ref, miolo))).filter(ImageFilter.GaussianBlur(9)), np.float32)
    x0, y0, x1, y1 = 40, 40, 504, 212
    cov = np.zeros((H, W), np.float32)
    cov[y0:y1, x0:x1] = letras(JOGOS["ed4"][0], x1 - x0, y1 - y0, VERSOES["ABC".index(versao)])
    sombra = np.asarray(Image.fromarray(np.uint8(np.roll(cov, (7, 7), (0, 1)) * 255)).filter(ImageFilter.GaussianBlur(4)), np.float32)
    cov = cov[..., None]
    logo = 250 * (1 - sombra[..., None] / 255 * .55)
    logo = logo * (1 - cov) + cor * cov
    sub = np.s_[216:262, 167:425]                        # o subtítulo latino, copiado do original
    legenda = np.where((np.ptp(ref[sub], axis=-1) < 40)[..., None], ref[sub], 250)

    def quadro(t, orig):
        if 18.6 <= t < 22.8:
            forca = min(1, (t - 18.6) / .9, (22.8 - t) / .6)
            out = 250 + (logo - 250) * forca
            out[sub] += (legenda - 250) * min(forca, max(0, (t - 19.4) / .5))
            if t < 20.8:
                return out
            # o anel e o pássaro são cinzentos e largos; o que sobra das letras japonesas (sombra, contorno) fica junto do
            # vermelho ou é fino, e sai na abertura de 9 pontos
            o = orig.astype(np.float32)
            vermelho = dilata(o[..., 0] - o[..., 1] > 30, 6)
            cinza = (np.ptp(o, axis=-1) < 60) & (o.min(-1) > 45) & (o.max(-1) < 238) & ~vermelho
            novo = np.asarray(Image.fromarray(np.uint8(cinza) * 255).filter(ImageFilter.MinFilter(9)).filter(ImageFilter.MaxFilter(11))) > 0
            novo &= (o.max(-1) < 244)
            novo[sub] = False
            m = Image.fromarray(np.uint8(novo) * 255)
            m = np.asarray(m.filter(ImageFilter.GaussianBlur(1)), np.float32)[..., None] / 255
            return out * (1 - m) + np.minimum(out, o) * m
    troca_quadros("ED4OP2.avi", saida, quadro)


if __name__ == "__main__":
    op2(Path(sys.argv[1]), sys.argv[2].upper()) if sys.argv[2:] else op1(Path(sys.argv[1]))
