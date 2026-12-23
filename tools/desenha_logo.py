"""Rascunhos dos logotipos em inglês, com a cor, a textura e o contorno do original.

py -X utf8 tools/desenha_logo.py  ->  docs/fotos_fonte/<jogo>/logotipo.png (original e 3 versões, em cada tamanho)
Lê work/img/<jogo>; não grava nada no jogo.
"""
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import desenha

ROOT = Path(__file__).resolve().parent.parent
FONTES = "C:/Windows/Fonts/"
# versão: (nome, fonte, inclinação, aspereza do pincel, engrossa)
VERSOES = [("A: Palatino", "palabi.ttf", 0, 0, 1),
           ("B: Segoe Script", "segoescb.ttf", 0, 0, 0),
           ("C: Gabriola", "Gabriola.ttf", .12, 0, 1)]
# jogo: (nome, [(imagem, caixa do logotipo, critério da tinta, fundo limpo ou None, raio do contorno)])
JOGOS = {
    "ed3": (["The White", "Witch"], [
        ("DT13_0641", (90, 6, 550, 191), lambda a: (a[..., 2] - a[..., 0] > 40) & (a[..., 2] > 150), "branco", 0, dict(liso=True)),
        ("DT13_0355", (14, 8, 364, 162), lambda a: a.min(-1) > 205, "DT13_0325", 3),
        ("DT13_1093", (0, 0, 352, 149), lambda a: a.min(-1) > 236, "remendo", 3)]),
    "ed4": (["A Tear of", "Vermilion"], [
        ("SYSTEM_0004", (30, 24, 300, 122), lambda a: (a[..., 0] > 140) & (a[..., 2] < 90), "preto", 2,
         dict(preserva=(93, 100, 197, 113), gradiente=True, eco=(40, -4, .2), ate=101)),
        ("EFFECT_0044", (220, 6, 405, 90), lambda a: (a[..., 0] > 110) & (a[..., 2] < 90), "preto", 4,
         dict(preserva=(270, 66, 367, 79), gradiente=True, ate=67))]),
    "ed5": (["Cagesong", "of the Ocean"], [
        ("ED5_DT07_sc03_bg2_bmp", (40, 108, 600, 300), lambda a: (a[..., 0] - a[..., 2] > 30) & (a[..., 1] < 60), "remendo", 1),
        ("ED5_DT09_0041", (400, 8, 612, 96), lambda a: a.min(-1) > 130, "remendo", 2),
        ("ED5_DT02_0526", (14, 86, 184, 150), lambda a: a.min(-1) > 200, "chapado", 5)]),
}


def dilata(m, n):
    return np.asarray(Image.fromarray(m).filter(ImageFilter.MaxFilter(2 * n + 1))) if n else m


def espalha(cor, sabe):
    """Leva a cor dos pontos conhecidos para os outros, em anéis: a textura do original vira a tinta do inglês."""
    cor, sabe = cor.astype(np.float32).copy(), sabe.copy()
    while not sabe.all():
        soma, n = np.zeros_like(cor), np.zeros(sabe.shape, np.float32)
        for d in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            v = np.roll(sabe, d, (0, 1))
            soma += np.where(v[..., None], np.roll(cor, d, (0, 1)), 0)
            n += v
        novo = ~sabe & (n > 0)
        if not novo.any():
            break
        cor[novo] = soma[novo] / n[novo, None]
        sabe |= novo
    return cor


REMENDOS = {}


def remenda(a, falta, lado=11):
    """Preenche os pontos de `falta` com pedaços da própria imagem, da borda para dentro (textura, não borrão)."""
    r = lado // 2
    im = np.pad(a.astype(np.float32), ((r, r), (r, r), (0, 0)), "reflect")
    falta = np.pad(falta, r)
    sabe = ~falta
    ys, xs = np.nonzero(np.asarray(Image.fromarray(sabe).filter(ImageFilter.MinFilter(lado))))
    ok = (ys >= r) & (ys < im.shape[0] - r) & (xs >= r) & (xs < im.shape[1] - r)
    ys, xs = ys[ok], xs[ok]
    d = np.arange(-r, r + 1)
    fontes = np.random.default_rng(7).permutation(len(ys))[:12000]
    pecas = im[ys[fontes, None, None] + d[:, None], xs[fontes, None, None] + d]
    onde = np.stack([ys[fontes], xs[fontes]], 1)
    while falta.any():
        conhece = np.asarray(Image.fromarray(np.uint8(~falta) * 255).filter(ImageFilter.BoxBlur(r)), np.float32)
        y, x = np.unravel_index(np.argmax(np.where(falta, conhece, -1)), falta.shape)
        janela = np.s_[y - r:y + r + 1, x - r:x + r + 1]
        k = ~falta[janela]
        erro = ((pecas[:, k] - im[janela][k]) ** 2).sum((1, 2)) + ((onde - (y, x)) ** 2).sum(1) * .02 * k.sum()
        novo = falta[janela].copy()
        im[janela][novo] = pecas[erro.argmin()][novo]
        falta[janela] = False
    return im[r:-r, r:-r]


def letras(linhas, w, h, versao):
    """Máscara w x h do nome, no maior corpo que cabe."""
    _, fonte, inclina, aspereza, grosso = versao
    E = 4                                                # desenha em 4x e reduz: borda lisa
    W, H = w * E, h * E
    for size in range(H, 8, -2):
        f = ImageFont.truetype(FONTES + fonte, size)
        caixas = [f.getbbox(s) for s in linhas]
        alt = [b[3] - b[1] for b in caixas]
        passo = max(alt) + size * .07                    # uma linha não encosta na outra
        total = alt[0] + passo * (len(linhas) - 1)
        if max(b[2] - b[0] for b in caixas) * (1 + inclina / 3) <= W * .95 and total <= H * .94:
            break
    im = Image.new("L", (W, H))
    d = ImageDraw.Draw(im)
    y = (H - total) / 2
    for s, b in zip(linhas, caixas):
        d.text(((W - (b[2] - b[0])) / 2 - b[0], y - b[1]), s, 255, f, stroke_width=grosso * max(size // 90, 1))
        y += passo
    if inclina:
        im = im.transform(im.size, Image.AFFINE, (1, inclina, -inclina * H / 2, 0, 1, 0), Image.BICUBIC)
    if aspereza:                                         # borda de pincel: ruído fixo, igual em toda rodada
        rng = np.random.default_rng(7)
        ruido = rng.random((H // (3 * E) + 2, W // (3 * E) + 2))
        ruido = np.asarray(Image.fromarray((ruido * 255).astype(np.uint8)).resize((W, H), Image.BICUBIC), np.float32) / 255 - .5
        liso = np.asarray(im.filter(ImageFilter.GaussianBlur(E * .9)), np.float32)
        borda = (liso > 24) & (liso < 232)               # o ruído só mexe na borda: longe dela não nascem respingos
        im = Image.fromarray(np.where(liso + borda * ruido * 260 * aspereza * min(1, h / 130) > 128, 255, 0).astype(np.uint8))
    return np.asarray(im.resize((w, h), Image.LANCZOS), np.float32) / 255


def aplica(jogo, item, linhas, versao):
    nome, (x0, y0, x1, y1), tinta, limpo, raio, *extra = item
    op = extra[0] if extra else {}
    pasta = ROOT / "work" / "img" / jogo
    im = np.asarray(Image.open(pasta / f"{nome}.png").convert("RGB")).astype(np.int16)
    a = im[y0:y1, x0:x1]
    m = tinta(a)
    if "preserva" in op:                                 # o subtítulo latino fica como está
        px0, py0, px1, py1 = op["preserva"]
        m = m.copy()
        m[py0 - y0:py1 - y0, px0 - x0:px1 - x0] = False
    assert m.any(), nome
    fora = ~dilata(m, raio + 2)
    if limpo == "remendo":
        if nome not in REMENDOS:                         # o mesmo fundo serve às três versões
            buraco = np.zeros(im.shape[:2], bool)
            buraco[y0:y1, x0:x1] = dilata(m, raio + 4)
            REMENDOS[nome] = remenda(im, buraco)[y0:y1, x0:x1]
        fundo = REMENDOS[nome]
    elif limpo == "chapado":                             # cartão sobre fundo de uma cor só
        fundo = np.where(dilata(m, raio + 4)[..., None], np.median(a[~dilata(m, raio + 4)], 0), a).astype(np.float32)
    elif limpo == "preto":
        fundo = np.zeros(a.shape, np.float32)
    elif limpo == "branco":
        fundo = np.full(a.shape, 255, np.float32)
    elif limpo:
        mod = desenha.modulo(jogo)                      # quadro do próprio jogo, sem o logotipo
        arq, chave = (mod.LISTA | mod.EXTRAS)[limpo]
        fundo = np.asarray(Image.fromarray(mod.ver((mod.GAME / arq).read_bytes(), chave)).convert("RGB"))[y0:y1, x0:x1].astype(np.float32)
    paint = espalha(a, m & ~dilata(~m, 1) if (m & ~dilata(~m, 1)).sum() > 50 else m)
    c = np.zeros(m.shape, np.float32)
    alto = op.get("ate", y1) - y0                        # o nome não passa por cima do subtítulo
    c[:alto] = letras(linhas, x1 - x0, alto, versao)
    if op.get("liso"):                                   # cor cheia única: sem os brancos da animação original
        paint = np.zeros(a.shape, np.float32) + np.median(a[m], 0)
    if op.get("gradiente"):                              # degradê de cima para baixo, medido linha a linha
        vivo = m & ~dilata(~m, 1)
        linhas_y = [y for y in range(a.shape[0]) if vivo[y].sum() > 3]
        cor = np.array([np.median(a[y][vivo[y]], 0) for y in linhas_y])
        tem = np.flatnonzero((c > .4).any(1))
        paint = np.zeros(a.shape, np.float32)
        for linha in np.split(tem, np.flatnonzero(np.diff(tem) > 1) + 1):    # o degradê inteiro em cada linha
            t = np.linspace(linhas_y[0], linhas_y[len(linhas_y) * 2 // 3], len(linha))
            paint[linha] = np.stack([np.interp(t, linhas_y, cor[:, k]) for k in range(3)], -1)[:, None]
        paint = espalha(paint, paint.any(-1))
    out, dentro = fundo.copy(), c > .4
    for r in range(raio, 0, -1):                         # contorno e brilho: a cor mediana do original a cada distância
        anel = dilata(m, r) & ~dilata(m, r - 1)
        if not anel.any():
            continue
        dif = np.median((a - fundo)[anel], 0)
        novo = dilata(dentro, r) & ~dilata(dentro, r - 1)
        out[novo] = np.clip(fundo[novo] + dif, 0, 255)
    if "eco" in op:                                      # a segunda letra apagada, deslocada, do original
        dx, dy, forca = op["eco"]
        e = np.roll(c, (dy, dx), (0, 1))[..., None] * forca
        out = out * (1 - e) + paint * e
    out = out * (1 - c[..., None]) + paint * c[..., None]
    if "preserva" in op:
        out[py0 - y0:py1 - y0, px0 - x0:px1 - x0] = a[py0 - y0:py1 - y0, px0 - x0:px1 - x0]
    r = im.copy()
    r[y0:y1, x0:x1] = np.clip(out + .5, 0, 255)
    return r.astype(np.uint8)


def main():
    for jogo, (linhas, itens) in JOGOS.items():
        colunas = []
        for item in itens:
            nome, (x0, y0, x1, y1) = item[0], item[1]
            antes = Image.open(ROOT / "work" / "img" / jogo / f"{nome}.png").convert("RGB")
            corte = (max(x0 - 8, 0), max(y0 - 8, 0), min(x1 + 8, antes.width), min(y1 + 8, antes.height))
            colunas.append([("original " + nome, antes.crop(corte))] +
                           [(v[0], Image.fromarray(aplica(jogo, item, linhas, v)).crop(corte)) for v in VERSOES])
        W = sum(c[0][1].width + 16 for c in colunas)
        H = sum(x[1].height + 18 for x in colunas[0])
        folha = Image.new("RGB", (W, H), (110, 0, 110))
        d = ImageDraw.Draw(folha)
        x = 0
        for c in colunas:
            y = 0
            for i, (rotulo, im) in enumerate(c):
                alto = colunas[0][i][1].height
                d.text((x + 2, y + 2), rotulo, fill=(255, 255, 0))
                folha.paste(im, (x, y + 16))
                y += alto + 18
            x += c[0][1].width + 16
        saida = ROOT / "docs" / "fotos_fonte" / jogo / "logotipo.png"
        folha = folha.resize((folha.width * 2, folha.height * 2), Image.LANCZOS)     # em 2x para ela enxergar
        folha.save(saida)
        print(saida, folha.size)


if __name__ == "__main__":
    assert letras(["Ab"], 60, 30, VERSOES[0]).max() > .9
    main()
