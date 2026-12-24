"""Logotipos em inglês, com a cor, a textura e o contorno do original.

py -X utf8 tools/desenha_logo.py     ->  docs/fotos_fonte/<jogo>/logotipo.png (original e 3 versões, em cada tamanho)
py -X utf8 tools/desenha_logo.py B   ->  PNGs de todos os lugares, na versão B, em work/tmp/desenha/<jogo> (o gravador lê de lá)
Fundos sem letra em work/tmp/desenha/fundos (arte do jogo: fora do git). Não grava nada no jogo.
"""
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import desenha
import desenha_creditos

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
        ("DT13_0355", (14, 8, 364, 162), lambda a: a.min(-1) > 205, ("DT13_0275", 128, 104), 3),
        ("DT13_1093", (0, 0, 352, 149), lambda a: a.min(-1) > 236, ("DT13_1055", 136, 6), 3),
        ("DT14_0317", (86, 8, 232, 66), lambda a: np.abs(a - (225, 181, 141)).sum(-1) > 60, "chapado", 1)]),
    "ed4": (["A Tear of", "Vermilion"], [
        # eco: o original tem uma cópia escura a 40 pontos; em latim lê-se "of of", então só é apagada
        ("SYSTEM_0004", (30, 24, 300, 122), lambda a: (a[..., 0] > 140) & (a[..., 2] < 90), "esmaece", 2,
         dict(preserva=(93, 100, 197, 113), gradiente=True, eco=(40, -4), ate=101)),
        ("EFFECT_0044", (220, 6, 405, 90), lambda a: (a[..., 0] > 110) & (a[..., 2] < 90), "esmaece", 4,
         dict(preserva=(270, 66, 367, 79), gradiente=True, ate=67))]),
    "ed5": (["Cagesong", "of the Ocean"], [
        ("ED5_DT07_sc03_bg2_bmp", (40, 108, 600, 300), lambda a: (a[..., 0] - a[..., 2] > 30) & (a[..., 1] < 60), "suave", 1),
        ("ED5_DT09_0041", (400, 8, 612, 96), lambda a: a.min(-1) > 130, ("ED5_DT09_0016",), 2,
         dict(preserva=(456, 82, 560, 95), ate=82)),
        ("ED5_DT02_0526", (14, 86, 192, 150), lambda a: a.min(-1) > 200, "chapado", 5),
        ("ED5_DT09_0013", (184, 1, 330, 57), lambda a: a.min(-1) > 190, "chapado", 1, dict(nome=["The White", "Witch"])),
        # o jogo para a tela pintando o último quadro (x + 16) onde o sc03_bg2 é vermelho: a caixa é a do bg2 menos 16
        ("ED5_DT07_sc03_07_mmv_q000", (24, 108, 584, 300), lambda a: a.max(-1) > 40, "preto", 1)]),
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


@lru_cache(None)
def quadro(jogo, nome):
    """Imagem do jogo (RGB), exportada ou não."""
    mod = desenha.modulo(jogo)
    todos = mod.LISTA | getattr(mod, "EXTRAS", {})
    if nome.startswith("DT13_") and nome not in todos:   # quadro fora da lista: a paleta é a do último da animação
        todos[nome] = ("ED3_DT13.DAT", ("pic", int(nome[5:]), 37, 13))
    if nome.startswith("ED5_DT09_") and nome not in todos:  # telas sem logotipo, fora da lista de texto
        todos[nome] = ("ED5_DT09.DAT", ("menu", nome[-4:]))
    arq, chave = todos[nome]
    return np.asarray(Image.fromarray(mod.ver((mod.GAME / arq).read_bytes(), chave)).convert("RGB"))


def suave(a, falta, y0, y1):
    """Fundo sem quadro limpo: a cor vem de um borrão largo dos vizinhos e a textura, da faixa de cima e da de baixo
    refletidas, misturadas aos poucos. Sem blocos. y0, y1: o logotipo vai de uma linha a outra."""
    def borra(x, peso, r):
        g = np.exp(-.5 * (np.arange(-2 * r, 2 * r + 1) / r) ** 2)

        def f(c):                                        # o Pillow não borra números reais
            for eixo in (0, 1):
                c = np.apply_along_axis(lambda v: np.convolve(np.pad(v, 2 * r, "reflect"), g / g.sum(), "valid"), eixo, c)
            return c
        n = f(peso)
        return np.stack([f(x[..., k] * peso) for k in range(3)], -1) / np.maximum(n, 1e-3)[..., None]
    a = a.astype(np.float32)
    cheio = np.ones(falta.shape, np.float32)
    grao = a - borra(a, cheio, 6)
    y = np.arange(y0, y1)
    cima = np.clip(2 * y0 - y - 1, 0, y0 - 1)
    baixo = np.clip(2 * (y1 + 40) - y - 1, y1 + 40, len(a) - 1)          # pula o subtítulo, logo abaixo
    t = ((y - y0) / (y1 - y0))[:, None, None]
    t = t * t * (3 - 2 * t)
    textura = np.zeros_like(a)
    textura[y0:y1] = (1 - t) * grao[cima] + t * grao[baixo]
    liso = borra(a, (~falta).astype(np.float32), 22)
    mistura = np.asarray(Image.fromarray(falta).filter(ImageFilter.MaxFilter(9)).convert("L").filter(ImageFilter.GaussianBlur(4)),
                         np.float32)[..., None] / 255
    mistura = np.maximum(mistura, falta[..., None])
    return np.clip(a * (1 - mistura) + (liso + textura) * mistura, 0, 255)


@lru_cache(None)
def fundo_limpo(jogo, k):
    """Imagem inteira do item k sem o logotipo."""
    nome, (x0, y0, x1, y1), tinta, limpo, raio, *extra = JOGOS[jogo][1][k]
    im = quadro(jogo, nome)
    out = im.astype(np.float32).copy()
    caixa = np.s_[y0:y1, x0:x1]
    m = np.zeros(im.shape[:2], bool)
    m[caixa] = tinta(im[caixa].astype(np.int16))
    if limpo == "esmaece":                               # preto só em volta das letras e da cópia de trás (eco), com borda macia
        m[caixa] = (im[caixa][..., 0] > 70) & (im[caixa][..., 2] < 90)    # também as pontas escuras dos traços
        if eco := (extra[0].get("eco") if extra else None):
            m = m | dilata(np.roll(m, (eco[1], eco[0]), (0, 1)), 5)     # as pontas da cópia são mais escuras que o corte
        w = Image.fromarray(dilata(m, raio + 7)).convert("L").filter(ImageFilter.GaussianBlur(4))
        out *= 1 - np.maximum(np.asarray(w, np.float32) / 255, dilata(m, raio + 2))[..., None]
    elif limpo == "preto":
        out[caixa] = 0
    elif limpo == "branco":
        out[caixa] = 255
    elif limpo == "chapado":                             # cartão sobre fundo de uma cor só
        furo = dilata(m, raio + 4)
        out[furo] = np.median(im[caixa][~furo[caixa]], 0)
    elif limpo == "suave":
        out = suave(im, dilata(m, raio + 5), y0, y1)
    else:                                                # quadro do próprio jogo, sem o logotipo
        bg, dx, dy = (*limpo, 0, 0)[:3]
        out = quadro(jogo, bg)[dy:dy + im.shape[0], dx:dx + im.shape[1]].astype(np.float32)
    pasta = ROOT / "work" / "tmp" / "desenha" / "fundos"
    pasta.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.uint8(out + .5)).save(pasta / f"{jogo}_{nome}.png")
    return out


def letras(linhas, w, h, versao, vezes=1):
    """Máscara w x h do nome, no maior corpo que cabe. vezes: a mesma, maior (tools/arte.py)."""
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
    return np.asarray(im.resize((w * vezes, h * vezes), Image.LANCZOS), np.float32) / 255


def aplica(jogo, k, versao, pecas=None):
    """pecas: recebe a tinta, a cor do contorno a cada distância e o texto, para desenhar o mesmo em outro tamanho (tools/arte.py)."""
    linhas, itens = JOGOS[jogo]
    nome, (x0, y0, x1, y1), tinta, limpo, raio, *extra = itens[k]
    op = extra[0] if extra else {}
    im = quadro(jogo, nome).astype(np.int16)
    a = im[y0:y1, x0:x1]
    m = tinta(a)
    if "preserva" in op:                                 # o subtítulo latino fica como está
        px0, py0, px1, py1 = op["preserva"]
        m = m.copy()
        m[py0 - y0:py1 - y0, px0 - x0:px1 - x0] = False
    assert m.any(), nome
    fundo = fundo_limpo(jogo, k)[y0:y1, x0:x1]
    paint = espalha(a, m & ~dilata(~m, 1) if (m & ~dilata(~m, 1)).sum() > 50 else m)
    c = np.zeros(m.shape, np.float32)
    alto = op.get("ate", y1) - y0                        # o nome não passa por cima do subtítulo
    c[:alto] = letras(op.get("nome", linhas), x1 - x0, alto, versao)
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
    out, dentro, aneis = fundo.copy(), c > .4, {}
    for r in range(raio, 0, -1):                         # contorno e brilho: a cor mediana do original a cada distância
        anel = dilata(m, r) & ~dilata(m, r - 1)
        if not anel.any():
            continue
        dif = np.median((a - fundo)[anel], 0)
        aneis[r] = dif
        novo = dilata(dentro, r) & ~dilata(dentro, r - 1)
        out[novo] = np.clip(fundo[novo] + dif, 0, 255)
    out = out * (1 - c[..., None]) + paint * c[..., None]
    if pecas is not None:
        pecas.update(linhas=op.get("nome", linhas), caixa=(x0, y0, x1, y1), alto=alto, tinta=paint, aneis=aneis, fundo=fundo_limpo(jogo, k), preserva=op.get("preserva"))
    if "preserva" in op:
        out[py0 - y0:py1 - y0, px0 - x0:px1 - x0] = a[py0 - y0:py1 - y0, px0 - x0:px1 - x0]
    r = np.uint8(fundo_limpo(jogo, k) + .5) if limpo == "esmaece" else im.copy()    # a borda macia passa da caixa
    r[y0:y1, x0:x1] = np.clip(out + .5, 0, 255)
    return r.astype(np.uint8)


def credito(img, caixa, texto, vezes=1):
    """O pedaço da caixa com a linha de copyright: serifa como a original, na cor dela, espremida só na largura se precisar. vezes: maior (tools/arte.py)."""
    x0, y0, x1, y1 = caixa
    a = img[y0:y1, x0:x1].astype(np.float32)
    fundo = np.median(a.reshape(-1, 3), 0)
    longe = np.abs(a - fundo).sum(-1)
    cor = a[longe > longe.max() * .8].mean(0)
    f = ImageFont.truetype(FONTES + "times.ttf", (y1 - y0) * vezes * 4)
    l, t, r, b = f.getbbox(texto)
    cov = Image.new("L", (r - l, (y1 - y0) * vezes * 4))
    ImageDraw.Draw(cov).text((-l, ((y1 - y0) * vezes * 4 - (b - t)) / 2 - t), texto, 255, f)
    largo = min(cov.width // 4, (x1 - x0) * vezes)
    cov = np.asarray(cov.resize((largo, (y1 - y0) * vezes), Image.LANCZOS), np.float32)[..., None] / 255
    out = np.empty(((y1 - y0) * vezes, (x1 - x0) * vezes, 3), np.uint8)
    out[:] = fundo.astype(np.uint8)
    e = ((x1 - x0) * vezes - largo) // 2
    out[:, e:e + largo] = np.uint8(fundo + (cor - fundo) * cov + .5)
    return out


CREDITO = "The Legend of Heroes III: The White Witch  \u00a91994-1999 Nihon Falcom Corp."


def anima(jogo, nomes, k, versao):
    """Quadros em que o logotipo aparece aos poucos: o inglês entra com a mesma força (e o mesmo desfoque) do japonês."""
    nome, (x0, y0, x1, y1), tinta = JOGOS[jogo][1][k][:3]
    bg = fundo_limpo(jogo, k)
    orig = quadro(jogo, nome).astype(np.float32)
    novo = aplica(jogo, k, versao).astype(np.float32)
    m = np.zeros(orig.shape[:2], bool)
    m[y0:y1, x0:x1] = tinta(orig[y0:y1, x0:x1].astype(np.int16))
    cheio = (orig - bg)[m]
    for n in nomes:
        forca = float(np.clip(((quadro(jogo, n) - bg)[m] * cheio).sum() / (cheio ** 2).sum(), 0, 1))
        cam = Image.fromarray(np.uint8(np.clip(novo - bg + 255, 0, 510) / 2 + .5))
        cam = cam.filter(ImageFilter.GaussianBlur((1 - forca) * 3))
        yield n, np.uint8(np.clip(bg + (np.asarray(cam, np.float32) * 2 - 256) * forca, 0, 255) + .5)   # 256: sem logotipo dá 0 exato; 1 a mais sai da cor preta da paleta


def brilho(novo):
    """sc03_07.mmv: os riscos de luz e os anéis de cada quadro, repetidos sobre as letras inglesas."""
    mod = desenha.modulo("ed5")
    b = dict(mod.index((mod.GAME / "ED5_DT07.DAT").read_bytes()))["sc03_07.mmv"]
    quadros = np.stack([np.asarray(f.convert("RGB"), np.float32) for f in mod.mmv(b)])
    parado = np.median(quadros, 0)                       # o logotipo sem o que passa por ele
    tinta = parado.max(-1) > 40
    perto = dilata(tinta, 3)
    sub = np.zeros(tinta.shape, bool)
    sub[303:342, 150:470] = True
    letra = np.clip((novo.max(-1, keepdims=True).astype(np.float32) - 8) / 60, 0, 1) * ~sub[..., None]
    ys, xs = np.nonzero(tinta | (letra[..., 0] > 0))
    r = np.s_[ys.min():ys.max() + 1, xs.min():xs.max() + 1]      # só o retângulo do logotipo: a tela toda é lenta demais
    for i, q in enumerate(quadros):
        luz = np.zeros_like(q)
        luz[r] = espalha(np.where(tinta[..., None], q - parado, 0)[r], tinta[r])
        out = novo + luz * letra
        out = np.where(perto[..., None], out, np.maximum(out, q))     # anéis e triângulo, fora das letras
        out[sub] = q[sub]
        yield f"ED5_DT07_sc03_07_mmv_q{i:03}", np.uint8(np.clip(out, 0, 255) + .5)


def grava(versao, destino=lambda jogo: ROOT / "work" / "tmp" / "desenha" / jogo):
    v = VERSOES["ABC".index(versao)]
    for jogo, (_, itens) in JOGOS.items():
        pasta = destino(jogo)
        pasta.mkdir(parents=True, exist_ok=True)
        saidas = {item[0]: aplica(jogo, k, v) for k, item in enumerate(itens)}
        if jogo == "ed3":
            for n, img, caixa in (("DT13_0641", saidas["DT13_0641"], (120, 224, 520, 238)), ("DT13_1094", quadro(jogo, "DT13_1094"), (0, 1, 304, 15))):
                x0, y0, x1, y1 = caixa
                saidas[n] = img.copy()
                saidas[n][y0:y1, x0:x1] = credito(img, caixa, CREDITO)
            saidas |= anima(jogo, [f"DT13_{i:04}" for i in range(325, 355)], 1, v)
            saidas |= anima(jogo, [f"DT13_{i:04}" for i in range(1057, 1093)], 2, v)
            # "英雄伝説Ⅲ" (0296-0324): fica o título em latim que a animação já mostra e ele sai pela entrada ao contrário
            saidas |= {f"DT13_{n:04}": quadro(jogo, f"DT13_{290 if n <= 310 else 600 - n:04}") for n in range(296, 325)}
        if jogo == "ed5":                                # 0042: a mesma tela com a moldura do menu
            x0, y0, x1, y1 = itens[1][1]
            tela = quadro(jogo, "ED5_DT09_0042").copy()
            dif = (saidas["ED5_DT09_0041"].astype(int) != quadro(jogo, "ED5_DT09_0041")).any(-1)
            tela[dif] = saidas["ED5_DT09_0041"][dif]
            saidas["ED5_DT09_0042"] = tela
            for n in ("ED5_DT09_0041", "ED5_DT09_0042"):
                saidas[n] = desenha_creditos.sem_artigo_no_desenho(saidas[n], desenha_creditos.RODAPE_TELA)
            saidas |= brilho(saidas.pop("ED5_DT07_sc03_07_mmv_q000"))
            bg2 = saidas["ED5_DT07_sc03_bg2_bmp"].astype(int)
            vermelho = (bg2[..., 0] - bg2[..., 2] > 30) & (bg2[..., 1] < 60)
            furo = vermelho[:, 16:624] & (saidas["ED5_DT07_sc03_07_mmv_q090"].max(-1) <= 8)
            assert furo.sum() < vermelho.sum() * .01, f"{furo.sum()} pontos do bg2 sem letra no sc03_07"
        for nome, x in saidas.items():
            p = pasta / f"{nome}.png"
            if nome in ("ED5_DT02_0526", "EFFECT_0044", "DT14_0317", "ED5_DT09_0013") and p.exists():   # o resto da imagem (título, créditos) o desenha.py já fez
                mudou = (x != quadro(jogo, nome)).any(-1)
                base = np.array(Image.open(p).convert(Image.fromarray(x).mode))
                base[mudou] = x[mudou]
                x = base
            Image.fromarray(x).save(p)
        if jogo == "ed5":                                # as folhas dos capítulos repetem o logotipo pequeno da 0526
            a, novo = quadro(jogo, "ED5_DT02_0526"), saidas["ED5_DT02_0526"]
            mudou = (novo != a).any(-1)
            mudou[:80] = False                           # em cima vai o título de cada uma
            for n in (527, 535, 536, 537, 538, 539, 545, 546):
                p, c = pasta / f"ED5_DT02_{n:04}.png", quadro(jogo, f"ED5_DT02_{n:04}")
                base = np.array(Image.open(p).convert(Image.fromarray(c).mode)) if p.exists() else c.copy()
                base[mudou] = novo[mudou]
                Image.fromarray(base).save(p)
        print(jogo, len(saidas), "imagens")


def main():
    for jogo, (_, itens) in JOGOS.items():
        colunas = []
        for k, item in enumerate(itens):
            nome, (x0, y0, x1, y1) = item[0], item[1]
            antes = Image.fromarray(quadro(jogo, nome))
            corte = (max(x0 - 8, 0), max(y0 - 8, 0), min(x1 + 8, antes.width), min(y1 + 8, antes.height))
            colunas.append([("original " + nome, antes.crop(corte))] +
                           [(v[0], Image.fromarray(aplica(jogo, k, v)).crop(corte)) for v in VERSOES])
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
    grava(sys.argv[1].upper()) if sys.argv[1:] else main()
