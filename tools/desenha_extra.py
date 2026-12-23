"""Imagens que o desenha.py não mede sozinho: letra de pixel (balões, placas, ícones, dano), cartões de capítulo do ed5 e os
desenhos à mão do ed3. Cada função recebe a imagem original (RGB ou RGBA) e os blocos do TSV e devolve a imagem pronta."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont

# ---- letra de pixel: 7 pontos de maiúscula, 2 de descida, largura por letra

LETRAS = {  # "/" separa as fileiras; letra com 9 fileiras tem perna
    "A": ".##./#..#/#..#/####/#..#/#..#/#..#", "B": "###./#..#/#..#/###./#..#/#..#/###.", "D": "###./#..#/#..#/#..#/#..#/#..#/###.",
    "F": "####/#.../#.../###./#.../#.../#...", "G": ".##./#..#/#.../#.##/#..#/#..#/.###", "H": "#..#/#..#/#..#/####/#..#/#..#/#..#",
    "I": "###/.#./.#./.#./.#./.#./###", "M": "#...#/##.##/#.#.#/#.#.#/#...#/#...#/#...#", "P": "###./#..#/#..#/###./#.../#.../#...",
    "R": "###./#..#/#..#/###./#.#./#..#/#..#", "S": ".###/#.../#.../.##./...#/...#/###.", "T": "#####/..#../..#../..#../..#../..#../..#..",
    "W": "#...#/#...#/#...#/#.#.#/#.#.#/##.##/#...#", "E": "####/#.../#.../###./#.../#.../####", "N": "#..#/##.#/##.#/#.##/#.##/#..#/#..#",
    "a": "..../..../.##./...#/.###/#..#/.###", "c": "..../..../.###/#.../#.../#.../.###", "e": "..../..../.##./#..#/####/#.../.###",
    "d": "...#/...#/.###/#..#/#..#/#..#/.###",
    "g": "..../..../.###/#..#/#..#/#..#/.###/...#/.##.", "h": "#.../#.../###./#..#/#..#/#..#/#..#", "i": "#/./#/#/#/#/#",
    "k": "#.../#.../#..#/#.#./##../#.#./#..#", "l": "#./#./#./#./#./#./.#", "m": "...../...../##.#./#.#.#/#.#.#/#.#.#/#.#.#",
    "n": "..../..../###./#..#/#..#/#..#/#..#", "o": "..../..../.##./#..#/#..#/#..#/.##.", "p": "..../..../###./#..#/#..#/#..#/###./#.../#...",
    "r": "..../..../#.##/##../#.../#.../#...", "s": "..../..../.###/#.../.##./...#/###.", "t": ".#./.#./###/.#./.#./.#./..#",
    "u": "..../..../#..#/#..#/#..#/#..#/.###", "v": "...../...../#...#/#...#/.#.#./.#.#./..#..", "y": "..../..../#..#/#..#/#..#/#..#/.###/...#/.##.",
    "%": "##..#/##..#/...#./..#../.#.../#..##/#..##", " ": "../../../../../../..",
}
ESTREITAS = {  # 3 de largura, para três letras caberem num ícone de 16
    "A": ".#./#.#/#.#/###/#.#/#.#/#.#", "B": "##./#.#/#.#/##./#.#/#.#/##.", "C": ".##/#../#../#../#../#../.##", "D": "##./#.#/#.#/#.#/#.#/#.#/##.",
    "E": "###/#../#../##./#../#../###", "F": "###/#../#../##./#../#../#..", "K": "#.#/#.#/#.#/##./#.#/#.#/#.#", "L": "#../#../#../#../#../#../###",
    "N": "#.#/###/###/###/###/###/#.#", "P": "##./#.#/#.#/##./#../#../#..", "R": "##./#.#/#.#/##./#.#/#.#/#.#", "S": ".##/#../#../.#./..#/..#/##.",
    "T": "###/.#./.#./.#./.#./.#./.#.", "Z": "###/..#/..#/.#./#../#../###",
}
PLACAS = {"Fishing": "FISH", "Weapons": "ARMS", "Items": "ITEM", "INN": "INN", "Tavern": "BAR"}
PRETO, BRANCO = (0, 0, 0), (255, 255, 255)


def pixels(texto, letras=LETRAS):
    """Matriz de bool com o texto, um ponto entre as letras."""
    colunas = []
    for c in texto:
        g = letras[c].split("/")
        g += ["." * len(g[0])] * (9 - len(g))
        colunas += [np.array([[p == "#" for p in linha] for linha in g]), np.zeros((9, 1), bool)]
    return np.concatenate(colunas[:-1], 1)


def disco(m, r):
    out = m.copy()
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if dy * dy + dx * dx <= r * r + r:
                out |= np.roll(m, (dy, dx), (0, 1))
    return out


def escreve(img, texto, cx, cy, cor, contorno=None, letras=LETRAS):
    """cy: meio da altura de maiúscula."""
    g = pixels(texto, letras)
    y, x = int(round(cy - 3.5)), int(round(cx - g.shape[1] / 2))
    m = np.zeros(img.shape[:2], bool)
    m[y:y + 9, x:x + g.shape[1]] = g
    if contorno is not None:
        img[disco(m, 1) & ~m, :3] = contorno
        img[disco(m, 1) & ~m, 3:] = 255
    img[m, :3] = cor
    img[m, 3:] = 255


def comum(a):
    c, n = np.unique(a.reshape(-1, a.shape[-1]), axis=0, return_counts=True)
    return c[n.argmax()]


def baloes(F, blocos):
    """Balões (48 x 28), ícones (16 x 16) e o resto da folha DT02/0000 e DT09/0002."""
    out = F.copy()
    for b in blocos:
        if b["igual"]:
            continue
        x, y, w, h, t = b["x"], b["y"], b["w"], b["h"], b["linhas"][0]
        if w > 40:                                       # balão: letra preta no branco, sem contorno, como o kanji
            meio = out[y + 3:y + h - 5, x + 4:x + w - 4]
            meio[meio.astype(int).sum(-1) < 250] = comum(meio)
            escreve(out, t, x + w / 2, y + 11, PRETO)
            continue
        for cy in range(y, y + h, 16):                   # um ícone por estado
            meio = out[cy + 2:cy + 14, x + 2:x + 14]
            soma = meio.astype(int).sum(-1)
            claros = meio[soma > 60]                     # o fundo não é a sombra preta
            fundo = comum(claros)
            letra = meio[soma >= np.percentile(soma, 92)]
            cor, sombra = comum(letra), meio.reshape(-1, 3)[soma.ravel().argmin()].copy()
            if y >= 176 and x < 112:                     # estado e ALL/BCK: a fileira tem um ícone vazio, o fundo limpo
                vazio = 80 if cy < 224 else 112
                meio[...] = F[cy + 2:cy + 14, vazio + 2:vazio + 14]
            else:
                meio[...] = fundo
            escreve(out, t, x + 8, cy + 8, cor, sombra, ESTREITAS if len(t) > 2 else LETRAS)
    return out


def placa(F, blocos):
    out = F.copy()
    meio = out[6:27, 3:29]
    branco = meio.min(-1) > 200
    azul = comum(meio[(meio[..., 2] > meio[..., 0].astype(int) + 30)])
    verde = (meio[..., 1] > meio[..., 2].astype(int) + 20) | ((meio[..., 0] > 200) & (meio[..., 2] < 200))     # moldura
    meio[disco(branco, 2) & ~verde] = azul
    escreve(out, PLACAS[blocos[0]["linhas"][0]], 16, 16, BRANCO, PRETO)
    return out


def dano(F, blocos):
    """BATTLE/380: rótulo encostado nos algarismos; os dois sinais de % da quarta linha ficam."""
    out = F.copy()
    for k, b in enumerate(blocos):
        y, fim = b["y"], 63 if k == 3 else 93
        ate = 65 if k == 3 else 96                       # o brilho do japonês passa um pouco da caixa
        meio = F[y:y + 15, 1:fim]
        forte = meio[meio[..., 3] > 200]
        luz = forte[..., :3].astype(int).sum(-1)
        cor = comum(forte[luz >= np.percentile(luz, 80)])[:3]
        brilho = (cor * .3).astype(np.uint8)
        out[max(y - 1, 0):y + 16, :ate] = 0
        t = b["linhas"][0].replace(" %", "")
        g = pixels(t)
        m = np.zeros(out.shape[:2], bool)
        x = fim - 1 - g.shape[1]
        m[y + 3:y + 12, x:x + g.shape[1]] = g
        anel = disco(m, 1) & ~m
        out[anel, :3], out[anel, 3] = brilho, 255
        out[m, :3], out[m, 3] = cor, 255
    return out


def aros(F, blocos):
    """BATTLE/778: o aro é refeito pelo raio, com as cores dos dois quartos que o kanji não cobre; a palavra vai no meio."""
    out = F.copy()
    for b in blocos:
        x, y = b["x"], b["y"]
        aro = out[y - 1:y + 31, x - 1:x + 31]
        dy, dx = np.mgrid[-16:16, -16:16]                # centro do aro em (16, 16) da célula
        raio = np.rint(np.hypot(dy, dx)).astype(int)
        limpo = (dx * dy < 0) & (np.abs(dx) > 1) & (np.abs(dy) > 1)
        novo = aro.copy()
        for r in range(raio.max() + 1):
            amostra = aro[limpo & (raio == r)]
            novo[raio == r] = np.median(amostra, 0) if len(amostra) else aro[raio == r][-1] if r else aro[14, 18]
        aro[1:31, 1:31] = novo[1:31, 1:31]                # só dentro do retângulo do TSV
        escreve(out, b["linhas"][0], x + 15, y + 15, BRANCO, (16, 16, 16))
    return out


# ---- cartões de capítulo do ed5

PALATINO = "C:/Windows/Fonts/pala.ttf"


def mascara(shape, path, texto, size, cx, base):
    """Cobertura (0 a 255) de uma linha centrada em cx, com a linha de base em base."""
    im = Image.new("L", (shape[1], shape[0]))
    ImageDraw.Draw(im).text((round(cx), round(base)), texto, 255, ImageFont.truetype(path, size), anchor="ms")
    return np.asarray(im)


def maior(path, texto, largura, maxh, teto=40):
    """Maior corpo com o texto até `largura` e a maiúscula até `maxh`."""
    for size in range(teto, 8, -1):
        f = ImageFont.truetype(path, size)
        if f.getlength(texto) <= largura and -f.getbbox("H", anchor="ls")[1] <= maxh:
            return size
    return 9


def subtitulo(path, texto, largura, alto1, alto2):
    """-> (corpo, [linhas]): uma linha, ou duas (as mais parecidas) se assim a letra ficar maior."""
    um = maior(path, texto, largura, alto1)
    pal = texto.split()
    dois = [(min(maior(path, a, largura, alto2), maior(path, c, largura, alto2)), -max(len(a), len(c)), [a, c])
            for a, c in ((" ".join(pal[:k]), " ".join(pal[k:])) for k in range(1, len(pal)))]
    melhor = max(dois, default=(0, 0, []))
    return (melhor[0], melhor[2]) if melhor[0] > um + 1 else (um, [texto])


def fita(F, blocos, path):
    """DT02/0526 a 0546: letra branca, contorno preto, azul-escuro e azul-claro em volta, e um fio inteiro com o mesmo brilho."""
    out = F.copy()
    regiao = out[:80, 14:244]
    brilho = np.zeros(regiao.shape[:2], bool)
    for cor in ((5, 70, 201), (91, 180, 255), (24, 24, 24), (24, 26, 26), (254, 254, 254), (203, 199, 196), (104, 101, 100)):
        brilho |= (regiao == cor).all(-1)
    regiao[brilho] = (94, 93, 92)
    rot, sub = (b["linhas"][0] for b in blocos[:2])
    core = np.zeros(F.shape[:2], np.uint8)
    core[33, 78:237] = 255                               # o fio
    size = min(maior(path, s, 112, 20) for s in ("Chapter 7", "Prologue"))
    # o jogo não desenha as células de 16x16 que só têm o quadrado de marcação (a primeira é uma delas): o rótulo não entra nelas
    marca = {tuple(c) for c in F[:16, :16].reshape(-1, 3)}
    livre = next(c for c in range(1, 16) if not {tuple(p) for p in F[16:32, c * 16:c * 16 + 16].reshape(-1, 3)} <= marca)
    f = ImageFont.truetype(path, size)
    topo = 19 - f.getbbox(rot, anchor="ls")[1]           # linha de base com o alto das letras na segunda fileira
    if f.getlength(rot) > 238 - 16 * livre:             # DT02/0539: a segunda também é quase toda marcada, desce para a terceira
        topo += 16
    core[33, 78:237] = 0
    fio = max(33, topo + 6)
    core[fio, 78:237] = 255
    core = np.maximum(core, mascara(F.shape, path, rot, size, 236 - f.getlength(rot) / 2, max(27, topo)))
    size, linhas = subtitulo(path, sub, 212, 20, 13)
    for s, base in zip(linhas, (fio + 18, 77) if len(linhas) > 1 else (min(76, max(66, fio + 18)),)):
        core = np.maximum(core, mascara(F.shape, path, s, size, 128, base))
    m = core > 130
    for r, cor in ((5, (91, 180, 255)), (3, (5, 70, 201)), (2, (24, 24, 24))):
        anel = disco(m, r) & ~m
        anel[80:] = False
        out[anel] = cor
    out[(core > 60) & ~m] = (203, 199, 196)
    out[m] = (254, 254, 254)
    return out


def enfeitado(F, blocos, path):
    """DT02/0179 e 0476 a 0493: cartão com os arabescos; letra com a sombra que o original usa."""
    out = F.copy()
    fundo = comum(F[:64, :200])
    velho = np.zeros(F.shape[:2], bool)
    areas = [(0, 32, 50, 140), (32, 70, 0, 223)]         # rótulo (entre os arabescos) e subtítulo com furigana
    if len(blocos) > 2:
        areas = [(0, 32, 50, 111), (32, 70, 0, 223), (70, 112, 0, 256), (112, 144, 40, 215)]    # o 0179 tem os arabescos mais juntos
    for y0, y1, x0, x1 in areas:
        velho[y0:y1, x0:x1] = True
    velho &= (F != fundo).any(-1)
    cores, n = np.unique(F[velho], axis=0, return_counts=True)
    cor, sombra = cores[n.argsort()[::-1][:2]]
    a, b = (F == cor).all(-1) & velho, (F == sombra).all(-1) & velho
    _, dy, dx = max(((np.roll(a, (dy, dx), (0, 1)) & b).sum(), dy, dx) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx)
    out[velho] = fundo
    lugares = [(96, 23, 86, 19), (113, 60, 216, 20)]     # (meio, linha de base, largura, altura de maiúscula)
    if len(blocos) > 2:
        lugares[0] = (80, 23, 60, 19)
        lugares += [(128, 103, 236, 19), (128, 135, 170, 19)]
    for bloco, (cx, base, largura, maxh) in zip(blocos, lugares):
        texto = bloco["linhas"][0]
        size, linhas = subtitulo(path, texto, largura, maxh, 12) if base == 60 else (maior(path, texto, largura, maxh), [texto])
        for t, y in zip(linhas, (base - 9, base + 8) if len(linhas) > 1 else (base,)):
            m = mascara(F.shape, path, t, size, cx, y) > 110
            out[np.roll(m, (dy, dx), (0, 1)) & ~m] = sombra
            out[m] = cor
    return out


def musica(F, blocos, path):
    """DT02/0565 a 0585: nome da música e quem toca, em itálico com contorno, encostados à direita como o japonês."""
    out = F.copy()
    fundo = F[0, 0]
    faixa = out[:64]
    cores, n = np.unique(faixa[(faixa != fundo).any(-1)], axis=0, return_counts=True)
    ordem = cores[n.argsort()[::-1]]
    borda, letra = ordem[0], ordem[2 if blocos[0]["nome"] == "ED5_DT02_0585" else 1]          # pela quantidade: o exportador pode usar outra paleta, sem brilho confiável
    faixa[:] = fundo
    for b in blocos:
        texto, direita = b["linhas"][0], min(b["x"] + b["w"], 252)
        # a montagem (tools/ed5/images.py) alarga o que o jogo mostra até a imagem inteira: o limite é ela, não o japonês
        size = maior(path, texto, 236 - 22 * (texto[0] in "♪♫"), b["h"] - 5, 22)
        im = Image.new("L", (F.shape[1], F.shape[0]))
        base = b["y"] + b["h"] - 5
        f, d = ImageFont.truetype(path, size), ImageDraw.Draw(im)
        x = direita - 3 - f.getlength(texto)
        if texto[0] in "♪♫":                              # a nota do Palatino vira uma bolinha e a ♫ do Symbol é mais larga
            nota = ImageFont.truetype("C:/Windows/Fonts/seguisym.ttf", size)
            x = direita - 3 - f.getlength(texto[1:]) - nota.getlength(texto[0]) - 1
            d.text((x, base), texto[0], 255, nota, anchor="ls")
            x, texto = x + nota.getlength(texto[0]) + 1, texto[1:]
        d.text((x, base), texto, 255, f, anchor="ls")
        im = im.transform(im.size, Image.AFFINE, (1, .2, -.2 * base, 0, 1, 0), Image.BICUBIC)    # o itálico
        m = np.asarray(im) > 110
        out[disco(m, 2) & ~m] = borda
        out[m] = letra
    return out


# ---- desenhos à mão do ed3 (DT21)

MAO = "C:/Windows/Fonts/segoepr.ttf"
# caixas justas do japonês (x0, y0, x1, y1), limite de tinta, e o inglês: (texto, meio x, meio y, corpo), por bloco
DESENHOS = {
    "DT21_0000": (500, [(538, 220, 640, 468), (538, 452, 692, 493)], [[("I'm all", 642, 300, 27), ("tuckered", 642, 345, 27), ("out.", 642, 390, 27)]]),
    "DT21_0001": (620, [(598, 140, 696, 216), (620, 196, 696, 254), (621, 246, 692, 304), (622, 298, 686, 348), (604, 346, 668, 404),
                        (28, 164, 156, 194), (28, 188, 122, 236), (28, 232, 118, 282), (303, 404, 343, 434), (116, 184, 132, 199), (664, 338, 680, 354)],
                  [[("Map", 652, 168, 22), ("under", 652, 203, 22), ("construction", 650, 238, 18)],
                   [("That block", 90, 146, 20), ("goes over there", 90, 176, 20)], [("Whoa!", 322, 422, 18)]]),
    "DT21_0002": (450, [(205, 14, 668, 138)], [[("Plump Mice", 434, 82, 62)]]),
}


def desenho(F, blocos, nome, dilata, recompoe):
    limite, caixas, textos = DESENHOS[nome]
    tinta = F.astype(int).sum(-1) < limite
    m = np.zeros(tinta.shape, bool)
    for x0, y0, x1, y1 in caixas:
        m[y0:y1, x0:x1] = True
    fora = tinta & ~m & (nome != "DT21_0001")            # o que está ligado a traço de fora das caixas é desenho; no 0001 o
    while (mais := dilata(fora, 1) & tinta).sum() > fora.sum():
        fora = mais
    apaga = dilata(tinta & m & ~fora, 2) & ~dilata(fora, 1) & m
    out = recompoe(F.astype(np.float32), apaga)
    for bloco, linhas in zip(blocos, textos):
        cor = np.array((150, 150, 150) if bloco["n"] == "3" and nome == "DT21_0001" else (16, 16, 16), np.float32)
        for texto, cx, cy, size in linhas:
            im = Image.new("L", (F.shape[1], F.shape[0]))
            ImageDraw.Draw(im).text((cx, cy), texto, 255, ImageFont.truetype(MAO, size), anchor="mm", stroke_width=size > 60)
            a = np.asarray(im, np.float32)[..., None] / 255
            out = out * (1 - a) + cor * a
    return np.clip(out + .5, 0, 255).astype(np.uint8)


# o Z do mostrador de dinheiro do ed4, no lugar do S de ROSE ('#' letra, '.' sombra)
Z = ("#####", "#..##", "...##", "..##.", "..##.", ".##..", "##...", "##..#", "#####")


LATINOS = ("SYSTEM_0000", "SYSTEM_0003", "ED5_DT09_0013")     # o tsv manda trocar o texto que já é latino


def roze(F, x, y):
    """x, y: canto do S. Cada linha copia o degradê da haste do E (x + 6); o resto é a sombra."""
    out = F.copy()
    o = F[y:y + 9, x - 6:x - 1].reshape(-1, F.shape[2])       # a sombra de dentro do O, sem preto chapado
    sombra = np.median(o[np.argsort(o[:, :3].astype(int).sum(-1))[:len(o) // 3]], 0)
    out[y:y + 9, x - 1:x + 6] = sombra                        # o S começa uma coluna antes do Z
    for r, linha in enumerate(Z):
        for c, ponto in enumerate(linha):
            out[y + r, x + c] = F[y + r, x + 6] if ponto == "#" else sombra
    return out


def moeda(F, blocos, fonte):
    """DT02 0061 peça 1: o 枚 depois do número de moedas vira "c", nos mesmos tons do preto ao claro."""
    out, velho = F.copy(), F[16:32, :16]
    tons = np.unique(velho.reshape(-1, velho.shape[2]), axis=0)
    tons = tons[np.argsort(tons[:, :3].astype(int).sum(-1))]
    m = Image.new("L", (16, 16))
    ImageDraw.Draw(m).text((1, 13), blocos[0]["linhas"][0], 255, ImageFont.truetype(fonte, 17), anchor="ls")
    out[16:32, :16] = tons[np.rint(np.asarray(m) / 255 * (len(tons) - 1)).astype(int)]
    return out


def especial(nome):
    """A função (F, blocos, fonte, dilata, recompoe) que desenha esta imagem, ou None se o desenha.py dá conta."""
    if nome == "EFFECT_0044":
        import desenha_creditos                          # ele importa este módulo
        return lambda F, blocos, path, *_: desenha_creditos.ed4(F, blocos, path)
    if nome == "DT02_0061":
        return lambda F, blocos, path, *_: moeda(F, blocos, path)
    if nome == "DT14_0317":
        import desenha_creditos
        return lambda F, blocos, path, *_: desenha_creditos.ed3(F, blocos, path)
    if nome in LATINOS and nome.startswith("SYSTEM"):
        return lambda F, *_: roze(F, *((598, 397) if nome == "SYSTEM_0000" else (38, 29)))
    if nome in ("ED5_DT02_0000", "ED5_DT09_0002"):
        return lambda F, blocos, *_: baloes(F, blocos)
    if nome.startswith("ED5_DT01_"):
        return lambda F, blocos, *_: placa(F, blocos)
    if nome == "BATTLE_0380":
        return lambda F, blocos, *_: dano(F, blocos)
    if nome == "BATTLE_0778":
        return lambda F, blocos, *_: aros(F, blocos)
    if nome.startswith(("ED5_DT02_052", "ED5_DT02_053", "ED5_DT02_054")):
        return lambda F, blocos, path, *_: fita(F, blocos, path)
    if nome.startswith(("ED5_DT02_056", "ED5_DT02_057", "ED5_DT02_0580", "ED5_DT02_0581", "ED5_DT02_0582", "ED5_DT02_0583",
                        "ED5_DT02_0584", "ED5_DT02_0585")):
        return lambda F, blocos, path, *_: musica(F, blocos, path)
    if nome.startswith(("ED5_DT02_047", "ED5_DT02_048", "ED5_DT02_049", "ED5_DT02_0179")):
        return lambda F, blocos, path, *_: enfeitado(F, blocos, path)
    if nome in DESENHOS:
        return lambda F, blocos, path, dilata, recompoe: desenho(F, blocos, nome, dilata, recompoe)
    return None
