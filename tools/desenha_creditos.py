"""Créditos finais do V (ED5_DT09_0012) e os rodapés com "A Cagesong of the Ocean", que perde o artigo (título da nossa tabela).
Chamado pelo imagens_finais.py; o que já é latino e certo fica como no original.  python -X utf8 tools/desenha_creditos.py teste
"""
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import desenha
from desenha_extra import disco

MAGENTA = np.array((255, 0, 255))                       # o transparente dos créditos
AZUL = (141, 169, 213)                                  # letra dos cabeçalhos
# (y0, y1, x0, aspa, A, C, x1) da linha '... "A Cagesong of the Ocean"': a aspa anda para cima do A
RODAPE_DT09 = (3766, 3787, 8, 120, 125, 139, 303)
RODAPE_SC03 = (3, 21, 12, 122, 127, 142, 305)
RODAPE_TEXT14 = (34, 53, 5, 110, 115, 128, 283)
RODAPE_TELA = (321, 340, 112, 209, 213, 225, 524)         # ED5 DT09 0041 e 0042


def move(out, fonte, m, a, b, y0, y1, dx):
    """Copia para out os pontos marcados em m das colunas a..b de fonte, deslocados dx."""
    ys, xs = np.nonzero(m[y0:y1, a:b])
    out[ys + y0, xs + a + dx] = fonte[ys + y0, xs + a]


def sem_artigo(f, fundo, onde):
    y0, y1, x0, _, xa, xc, x1 = onde
    m = np.abs(f.astype(int) - fundo).max(-1) > 4
    out = f.copy()
    out[y0:y1, x0:x1] = fundo[y0:y1, x0:x1]
    dx = xc - xa
    move(out, f, m, x0, xa, y0, y1, dx - dx // 2)       # a linha continua centrada
    move(out, f, m, xc, x1, y0, y1, -(dx // 2))
    return out


def sem_artigo_no_desenho(f, onde):
    """sem_artigo quando o texto claro está sobre desenho: o fundo é o que se refaz por baixo das letras."""
    y0, y1, x0, _, _, _, x1 = onde
    r = f[y0:y1, x0:x1].astype(np.float32)
    fundo = f.copy()
    fundo[y0:y1, x0:x1] = desenha.recompoe(r, desenha.dilata(r.min(-1) > 55, 1)).astype(np.uint8)
    return sem_artigo(f, fundo, onde)


def escreve(img, xy, texto, fonte, tamanho, cor=(255, 255, 255), ancora="ls", largura=None):
    """Letra com contorno preto de um ponto, sem suavização fora da paleta."""
    while largura and ImageFont.truetype(fonte, tamanho).getlength(texto) > largura:
        tamanho -= 1
    m = Image.new("L", (img.shape[1], img.shape[0]))
    ImageDraw.Draw(m).text(xy, texto, 255, ImageFont.truetype(fonte, tamanho), anchor=ancora)
    m = np.asarray(m) > 110
    img[disco(m, 1) & ~m] = 0
    img[m] = cor


def linhas_de_tinta(tinta):
    """[(y0, y1)] das faixas com tinta."""
    d = np.flatnonzero(np.diff(np.r_[0, tinta.any(1).astype(int), 0]))
    return list(zip(d[::2], d[1::2]))


def creditos(F, blocos, fonte):
    out = sem_artigo(F, np.broadcast_to(MAGENTA, F.shape), RODAPE_DT09)
    limpa = lambda x0, y0, x1, y1: out.__setitem__((slice(y0, y1), slice(x0, x1)), MAGENTA)
    nomes = [b for b in blocos if b["x"] == 110]
    for b in nomes:
        x, y, w, h = b["x"], b["y"], b["w"], b["h"]
        # os kanji encostam uns nos outros em blocos densos: corta pelos vãos, no número de nomes que o tsv tem
        faixas = [(a, z) for a, z in linhas_de_tinta((F[y - 2:y + h + 3, x - 2:x + 110] != MAGENTA).any(-1)) if z - a > 4]
        textos = [t for t in b["linhas"] if t]
        assert len(faixas) == len(textos), (b["n"], len(faixas), textos)
        limpa(x - 2, y - 2, x + 160, y + h + 3)
        for (a, z), t in zip(faixas, textos):
            escreve(out, (x + 4, y - 2 + z - 2), t, fonte, 17)
    por = {b["n"]: b for b in blocos}
    limpa(0, 4, 312, 81)                                # o logotipo japonês; "THE LEGEND OF HEROES V" fica
    titulo = por["1"]["linhas"][0].split(" of ")
    for k, t in enumerate((titulo[0], "of " + titulo[1])):
        escreve(out, (156, 44 + 30 * k), t, fonte, 32, (225, 225, 225), ancora="ms", largura=290)
    b = por["19"]                                        # cabeçalho com iniciais maiores, como os outros
    limpa(0, b["y"] - 4, 312, b["y"] + b["h"] + 8)
    arial, grossa = "C:/Windows/Fonts/arial.ttf", "C:/Windows/Fonts/arialbd.ttf"
    partes = [(p[0], grossa, 17) if i == 0 else (p[1:], arial, 15) for p in (w + " " for w in b["linhas"][0].split()) for i in (0, 1)]
    larg = [ImageFont.truetype(f, s).getlength(t) for t, f, s in partes]
    x = 156 - sum(larg) / 2
    base = b["y"] + 15
    for (t, f, s), w in zip(partes, larg):
        escreve(out, (x, base), t, f, s, AZUL)
        x += w
    a, z = int(156 - sum(larg) / 2), int(156 + sum(larg) / 2) - 4
    out[base + 3:base + 6, a - 1:z + 1] = 0
    out[base + 4, a:z] = 255
    b = por["23"]
    limpa(60, b["y"] - 2, 260, b["y"] + b["h"] + 3)
    escreve(out, (156, b["y"] + 12), b["linhas"][0], grossa, 14, ancora="ms")
    b = por["30"]                                        # o FIELD Y desenhado fica; só a linha em japonês
    limpa(60, b["y"] + 25, 250, b["y"] + b["h"] + 3)
    escreve(out, (b["x"] + b["w"] - 6, b["y"] + 36), "Co., Ltd.", fonte, 13, ancora="rs")
    b = por["40"]
    limpa(0, b["y"] - 2, 312, b["y"] + b["h"] + 1)
    escreve(out, (156, b["y"] + 14), b["linhas"][0], fonte, 17, ancora="ms", largura=306)
    return out


def rodape_sc03(f, fundo):
    out = sem_artigo(f, fundo, RODAPE_SC03)
    m = np.abs(f.astype(int) - fundo).max(-1) > 4
    out[22:40] = fundo[22:40]                            # a linha de baixo não cabe em inglês: fica só o ©, centrado
    move(out, f, m, 145, 318, 22, 40, -70)
    return out


def rodape_titulo(f):
    """sc01_ttl: 'A Cagesong of the Ocean' sobre preto, o terceiro texto. Sai o "A" e a frase anda 8 pontos para o centro."""
    out = f.copy()
    if max(f[110:132, 66:74].max(), f[110:132, 256:266].max()) <= 40:     # a elipse já abriu: só a frase anda
        out[110:132, 74:257] = 0
        out[110:132, 83:249] = f[110:132, 91:257]
        return out
    t = np.linspace(0, 1, 17)[:, None]                  # só o "A": os arcos são quase deitados, cada linha refaz o que ele cobria
    out[111:131, 74:91] = np.rint(f[111:131, 73:74] * (1 - t) + f[111:131, 88:93].min(1, keepdims=True) * t)
    out[92:150, :-8] = out[92:150, 8:]                  # abrindo, a elipse passa por trás das letras: anda junto com a frase
    return out


def apaga(out, x0, y0, x1, y1):
    """Tira a letra branca (e a sombra) de uma caixa dos créditos do IV. A chama corre quase na vertical: cada coluna refaz o que
    a letra cobria entre o ponto limpo de cima e o de baixo."""
    r = out[y0 - 6:y1 + 6, x0:x1]                        # folga: os pontos limpos de fora da caixa
    m = (r[..., 2] > 30) & (r[..., 1] > 30)
    m[:6], m[-6:] = False, False
    m = desenha.dilata(m, 3)
    y = np.arange(len(r))
    for x in np.flatnonzero(m.any(0)):
        for c in range(3):
            r[m[:, x], x, c] = np.interp(y[m[:, x]], y[~m[:, x]], r[~m[:, x], x, c])
    r[m] = desenha.borra(r.astype(np.float32), 2.5)[m].astype(np.uint8)    # sem riscos de coluna


def sombreado(img, xy, texto, fonte, tamanho, cor=(255, 255, 255), ancora="ls"):
    """Letra lisa com sombra de um ponto, como a do IV."""
    m = Image.new("L", (img.shape[1], img.shape[0]))
    ImageDraw.Draw(m).text(xy, texto, 255, ImageFont.truetype(fonte, tamanho), anchor=ancora)
    a = np.asarray(m, np.float32)[..., None] / 255
    s = np.roll(a, (1, 1), (0, 1)) * .7
    img[:] = (img * (1 - s) * (1 - a) + np.array(cor) * a).astype(np.uint8)


def quebra(frases, f, largura):
    """Linhas de até `largura`, cada frase começando uma."""
    out = []
    for frase in frases:
        linha = ""
        for p in frase.split():
            if linha and f.getlength(f"{linha} {p}") > largura:
                out.append(linha)
                linha = p
            else:
                linha = f"{linha} {p}".strip()
        out.append(linha)
    return out


def cronologia(blocos, fonte):
    """-> (corpo, [(bloco, ano, linhas)]): o maior corpo em que todo ano cabe na altura que o japonês ocupa (x 130 a 618)."""
    for corpo in range(15, 8, -1):
        f, out = ImageFont.truetype(fonte, corpo), []
        for b in blocos:
            ano, primeira = b["linhas"][0].split(": ", 1)
            frases = [primeira, *b["linhas"][1:]]
            linhas = next((l for l in (quebra(frases, f, 488), quebra([" ".join(frases)], f, 488)) if len(l) * (corpo + 1) <= b["h"]), None)
            if linhas is None:
                break
            out.append((b, ano, linhas))
        else:
            return corpo, out
    raise ValueError("cronologia: não cabe")


def ed4(F, blocos, fonte):
    """EFFECT 44: os créditos e a cronologia que rolam no fim do IV. Os nomes já vêm em latim miúdo sobre os kanji: viram um só."""
    out = F[..., :3].copy()
    por = {b["n"]: b for b in blocos}
    for b in (b for b in blocos if b["tipo"] == "credito" and b["n"] != "21"):
        x, y, w, h = b["x"], b["y"], b["w"], b["h"]
        textos = [t for t in b["linhas"] if t]
        tinta = F[y - 2:y + h + 3, x:x + w, :3].astype(int)
        kanji = [(a, z) for a, z in linhas_de_tinta((tinta[..., 2] > 150) & (tinta[..., 1] > 150)) if z - a > 9]
        assert len(kanji) == len(textos), (b["n"], kanji, textos)
        apaga(out, x - 4, y - 3, x + w + 6, y + h + 4)
        xy, ancora = {"7": (308, "rs"), "16": (308, "rs"), "8": (326, "ls"), "17": (326, "ls")}.get(b["n"], (408, "rs"))
        for (a, z), t in zip(kanji, textos):
            sombreado(out, (xy, y - 2 + z - 1), t, fonte, 17, ancora=ancora)
    b = por["21"]
    apaga(out, b["x"] - 4, b["y"] - 3, b["x"] + b["w"] + 4, b["y"] + b["h"] + 4)
    for k, t in enumerate(b["linhas"]):
        sombreado(out, (318, b["y"] + 17 + 24 * k), t, fonte, 15, ancora="ms")
    b = por["22"]                                        # cabeçalho; o quadradinho e o fio embaixo ficam
    apaga(out, 29, b["y"] - 2, 262, b["y"] + 12)
    sombreado(out, (30, b["y"] + 10), "Gagharv Trilogy:", "C:/Windows/Fonts/arialbd.ttf", 12)
    sombreado(out, (135, b["y"] + 10), "A Chronology", "C:/Windows/Fonts/arial.ttf", 12, (190, 225, 225))
    anos = [b for b in blocos if 23 <= int(b["n"]) <= 52]
    apaga(out, 16, anos[0]["y"] - 4, 624, anos[-1]["y"] + anos[-1]["h"] + 4)
    corpo, linhas = cronologia(anos, fonte)
    for b, ano, texto in linhas:
        passo = min(22, b["h"] / len(texto))
        base = b["y"] + passo / 2 + corpo * .35
        if b["n"] in ("23", "24", "47"):                 # onde o japonês tem "B.G.": a era da tabela da série é G.C.
            sombreado(out, (18, base), "G.C.", fonte, corpo)
        sombreado(out, (69, base), ano.replace("G.C. ", ""), fonte, corpo)
        for k, t in enumerate(texto):
            sombreado(out, (130, base + k * passo), t, fonte, corpo)
    for n, cx, tamanho in (("53", 300, 17), ("54", 303, 16)):
        b = por[n]
        out[b["y"] - 5:b["y"] + b["h"] + 3, 110:500] = 0     # fundo preto: o título tem um halo que a chama não tem
        sombreado(out, (cx, b["y"] + b["h"] - 3), b["linhas"][0], fonte, tamanho, ancora="ms")
    return np.dstack([out, F[..., 3]]) if F.shape[2] == 4 else out


def ed3(F, blocos, fonte):
    """DT14 0317: os créditos que rolam no fim do III, letra clara sobre uma cor só; o logotipo do topo é do desenha_logo."""
    fundo, cor = np.array(F[2, 2, :3]), (255, 250, 180)
    out = F[..., :3].copy()
    def limpa(x0, y0, x1, y1):
        out[y0:y1, x0:x1] = fundo
    def linha(cx, base, t, tamanho, largura):
        while ImageFont.truetype(fonte, tamanho).getlength(t) > largura:
            tamanho -= 1
        m = Image.new("L", (out.shape[1], out.shape[0]))
        ImageDraw.Draw(m).text((cx, base), t, 255, ImageFont.truetype(fonte, tamanho), anchor="ms")
        a = np.asarray(m, np.float32)[..., None] / 255
        out[:] = (out * (1 - a) + np.array(cor) * a + .5).astype(np.uint8)
    for b in blocos:
        x, y, w, h = b["x"], b["y"], b["w"], b["h"]
        textos = [t for t in b["linhas"] if t]
        if b["tipo"] == "credito" and b["n"] != "21":
            tinta = np.abs(F[y - 2:y + h + 3, x:x + w, :3].astype(int) - fundo).sum(-1) > 60
            faixas = [(a, z) for a, z in linhas_de_tinta(tinta) if z - a > 7]
            assert len(faixas) == len(textos), (b["n"], faixas, textos)
            # centro, largura e corpo: três colunas (SPECIAL THANKS), duas (um risco no meio) ou uma; o corpo é um só por bloco
            if b["n"] in ("18", "19", "20"):
                cx, largo, tam = {"18": (56, 98), "19": (157, 96), "20": (261, 98)}[b["n"]] + (11,)
            elif b["n"] in ("5", "6", "7", "8", "12", "13"):
                cx, largo, tam = (80 if x < 150 else 232), 140, 13
            else:
                cx, largo, tam = x + w // 2, 280, 13
            limpa(x - 3, y - 2, x + w + 7, y + h + 3)                  # o kanji passa um pouco da caixa
            for (a, z), t in zip(faixas, textos):
                linha(cx, y - 2 + z - 2, t, tam, largo)
        elif b["n"] in ("21", "27"):
            limpa(4, y - 2, 310, y + h + 3)
            linha(156, y + h - 3, b["linhas"][0], 13, 300)
    limpa(135, 901, 262, 919)                            # "株式会社 池田印刷": o logotipo IKEDA já diz o nome
    limpa(118, 921, 250, 948)
    linha(152, 939, "Co., Ltd.", 12, 100)
    return np.dstack([out, F[..., 3]]) if F.shape[2] == 4 else out


def onde(texto, quadro):
    """Onde o quadro pequeno cai no bloco de texto (dx, dy) e que pontos dele são o próprio bloco, sem pássaro na frente."""
    r, p = (texto.sum(-1) < 150).astype(float), (quadro.sum(-1) < 150).astype(float)
    (H, W), (h, w) = r.shape, p.shape
    S = (H + h, W + w)
    nota = np.fft.irfft2(np.fft.rfft2(2 * r - 1, S) * np.conj(np.fft.rfft2(p, S)), S)
    dy, dx = np.unravel_index(nota.argmax(), S)
    dy, dx = int(dy - S[0] if dy >= H else dy), int(dx - S[1] if dx >= W else dx)
    y0, y1, x0, x1 = max(dy, 0), min(dy + h, H), max(dx, 0), min(dx + w, W)
    igual = np.zeros((h, w), bool)
    igual[y0 - dy:y1 - dy, x0 - dx:x1 - dx] = (quadro[y0 - dy:y1 - dy, x0 - dx:x1 - dx] == texto[y0:y1, x0:x1]).all(-1)
    letra = r[y0:y1, x0:x1] > 0
    certo = letra.sum() > 5 and igual[y0 - dy:y1 - dy, x0 - dx:x1 - dx][letra].mean() > .85
    return (dx, dy, igual) if certo else None


PASSARO = (52, 58, 55)                                  # o cinza do corpo; a letra é preta


def manchas(m):
    """Os grupos de pontos encostados de uma máscara, um por vez."""
    m = m.copy()
    for y, x in zip(*np.nonzero(m)):
        if not m[y, x]:
            continue
        pilha, pts, m[y, x] = [(y, x)], [], False
        while pilha:
            a, b = pilha.pop()
            pts.append((a, b))
            for u in range(max(a - 1, 0), min(a + 2, m.shape[0])):
                for v in range(max(b - 1, 0), min(b + 2, m.shape[1])):
                    if m[u, v]:
                        m[u, v] = False
                        pilha.append((u, v))
        out = np.zeros(m.shape, bool)
        out[tuple(np.transpose(pts))] = True
        yield out


def corpo_de_passaro(q):
    return np.abs(q[..., :3].astype(int) - PASSARO).sum(-1) < 60


def inteiro(alvo, perto, corpo, modelos):
    """O pássaro completo que melhor explica o pedaço visível (alvo): -> (máscara, cores) no quadro."""
    h, w = alvo.shape
    S = (h + 48, w + 48)
    ft = lambda m: np.fft.rfft2(m.astype(float), S)
    a, fora = ft(alvo), ft(~corpo & ~perto)
    melhor = None
    for t, cores in modelos:
        c = np.conj(ft(t))
        nota = np.fft.irfft2((2 * a - fora) * c, S)          # cobre o que se vê, sem sujar o céu à vista
        i, j = np.unravel_index(nota.argmax(), S)
        if melhor is None or nota[i, j] > melhor[0]:
            melhor = (nota[i, j], int(i if i < h else i - S[0]), int(j if j < w else j - S[1]), t, cores)
    _, y, x, t, cores = melhor
    m, px = np.zeros((h, w), bool), np.zeros((h, w, cores.shape[2]), cores.dtype)
    y0, y1, x0, x1 = max(y, 0), min(y + t.shape[0], h), max(x, 0), min(x + t.shape[1], w)
    pinta = desenha.dilata(np.pad(t, 1), 1)[1:-1, 1:-1] & (cores[..., :3].astype(int).sum(-1) < 520)   # corpo e a borda azulada
    m[y0:y1, x0:x1] = pinta[y0 - y:y1 - y, x0 - x:x1 - x]
    px[y0:y1, x0:x1] = cores[y0 - y:y1 - y, x0 - x:x1 - x]
    return m, px


def passaros(destino):
    """DT14 0065 a 0101: os pássaros passam sobre a narração de 0040 e cada quadrinho redesenha o pedaço dela; vai o inglês."""
    mod = desenha.modulo("ed3")

    def ver(n):
        arq, chave = mod.LISTA.get(f"DT14_{n:04}") or mod.EXTRAS[f"DT14_{n:04}"]
        return Image.fromarray(mod.ver((mod.GAME / arq).read_bytes(), chave)).convert("RGBA")
    velho = np.asarray(ver(40)).astype(int)
    novo = np.asarray(Image.open(destino("ed3") / "DT14_0040.png").convert("RGBA"))
    feitos = []
    def le(n):
        q = np.array(ver(n))
        if not (achou := onde(velho[..., :3], q[..., :3].astype(int))):
            return q, None
        dx, dy, igual = achou
        (h, w), (H, W) = igual.shape, velho.shape[:2]
        caixa = np.s_[max(dy, 0):min(dy + h, H), max(dx, 0):min(dx + w, W)]
        aqui = np.s_[max(dy, 0) - dy:min(dy + h, H) - dy, max(dx, 0) - dx:min(dx + w, W) - dx]
        v, ing = np.zeros((h, w, 3), int), np.zeros((h, w, 4), np.uint8)
        v[aqui], ing[aqui] = velho[caixa][..., :3], novo[caixa]
        dentro = np.zeros((h, w), bool)
        dentro[aqui] = True
        letra = desenha.dilata(dentro & (v.sum(-1) < 150), 1) & dentro      # o japonês, que está por cima dos pássaros
        return q, (igual, ing, dentro, letra)

    quadros = {n: le(n) for n in range(65, 102)}
    modelos = {}                                         # os pássaros que aparecem inteiros em algum quadro
    for q, achou in quadros.values():
        perto = desenha.dilata(achou[3], 3) if achou else np.zeros(q.shape[:2], bool)
        corpo = corpo_de_passaro(q)
        for m in manchas(desenha.dilata(corpo, 2)):         # asas e corpo do mesmo pássaro juntos
            m &= corpo
            y, x = np.nonzero(m)
            if len(y) < 60 or y.min() == 0 or x.min() == 0 or y.max() == q.shape[0] - 1 or x.max() == q.shape[1] - 1 or (m & perto).any():
                continue
            corte = np.s_[y.min() - 1:y.max() + 2, x.min() - 1:x.max() + 2]
            modelos[m[corte].tobytes() + bytes(m[corte].shape)] = (m[corte], q[corte].copy())
    for n, (q, achou) in quadros.items():
        if not achou:
            continue
        igual, ing, dentro, letra = achou
        corpo = corpo_de_passaro(q) & dentro
        out = q.copy()
        out[dentro] = ing[dentro]                           # o céu com o inglês; os pássaros voltam por cima
        for grupo in manchas(desenha.dilata(corpo & ~letra, 3)):
            alvo = grupo & corpo & ~letra
            if alvo.sum() < 8:                               # borda de letra japonesa, não é pássaro
                continue
            if (desenha.dilata(alvo, 2) & letra).any():      # a letra comeu parte dele: entra o pássaro inteiro mais parecido
                m, px = inteiro(alvo, letra, corpo, modelos.values())
                m &= dentro
                out[m] = px[m]
            else:
                m = desenha.dilata(alvo, 2) & ~igual & (q[..., :3].astype(int).sum(-1) < 520)
                out[m] = q[m]
        out[~dentro] = q[~dentro]
        tinta = dentro & (ing[..., :3].astype(int).sum(-1) < 150)           # o inglês por cima, como o original
        out[tinta] = ing[tinta]
        Image.fromarray(out).save(destino("ed3") / f"DT14_{n:04}.png")
        feitos.append(n)
    return feitos


def grava(destino, fonte):
    mod = desenha.modulo("ed5")
    pasta = destino("ed5")
    pasta.mkdir(parents=True, exist_ok=True)

    def ver(nome):
        arq, chave = mod.LISTA.get(nome) or mod.EXTRAS[nome]
        return mod.ver((mod.GAME / arq).read_bytes(), chave)

    def salva(nome, img):
        Image.fromarray(img.astype(np.uint8)).save(pasta / f"{nome}.png")

    salva("ED5_DT09_0012", creditos(ver("ED5_DT09_0012"), desenha.le_tsv_de("ed5", "ED5_DT09_0012"), fonte))
    videos = {"ED5_DT07_sc03_08_mmv": rodape_sc03, "ED5_DT07_sc01_ttl_mmv": None,
              "ED5_DT08_text14_mmv": lambda f, fundo: sem_artigo(f, fundo, RODAPE_TEXT14)}
    for video, muda in videos.items():
        arq, (_, item) = mod.LISTA[video]
        quadros = [np.asarray(f.convert("RGB")) for f in mod.mmv(dict(mod.index((mod.GAME / arq).read_bytes()))[item])]
        fundo = quadros[0].astype(int)                   # o quadro 0 não tem texto: é o fundo
        for i, f in enumerate(quadros):
            novo = muda(f, fundo) if muda else rodape_titulo(f) if i >= 146 else f
            if (novo != f).any():
                salva(f"{video}_q{i:03}", novo)
        if video == "ED5_DT08_text14_mmv":
            texto14 = fundo
    passaros(destino)
    bmp = "ED5_DT08_text14_f_bmp"
    salva(bmp, sem_artigo(ver(bmp), texto14, RODAPE_TEXT14))


def teste():
    f = np.zeros((4, 40, 3), np.uint8)
    f[1, 2], f[1, 10], f[1, 14], f[1, 20] = 1 * 99, 90, 80, 70         # letra, aspa, A, C
    out = sem_artigo(f, np.zeros_like(f, int), (0, 4, 0, 10, 14, 20, 30))
    assert list(np.flatnonzero(out[1].any(-1))) == [5, 13, 17], np.flatnonzero(out[1].any(-1))
    print("teste ok")


if __name__ == "__main__":
    teste()
