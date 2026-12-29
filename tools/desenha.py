"""Desenha o inglês de traducao/<jogo>/imagens.tsv no lugar do japonês (narração, título e canção). Grava PNGs para tools/imagens.py.
Uso: python -X utf8 tools/desenha.py <jogo> [--fonte CAMINHO.ttf] [--saida PASTA] [imagem ...]     ou: python -X utf8 tools/desenha.py teste
Modelo: imagem = fundo B + camada de texto (F - B). Nas animações cada quadro vale B + soma(a * borrão(F - B)) + resto; a, o borrão e o
resto (partículas) são medidos no original e repetidos com o texto novo. O que não se consegue fazer limpo vira uma linha "NÃO".
"""
import argparse
import csv
import importlib.util
import os
import re
import sys
import tempfile
from pathlib import Path

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")   # contas pequenas: com a máquina ocupada, várias linhas só atrapalham
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import desenha_extra as extra

ROOT = Path(__file__).resolve().parent.parent
FONTE = "C:/Windows/Fonts/pala.ttf"
TIPOS = ("narracao", "titulo", "cancao")
AVISOS = ("botao", "placa", "outro", "musica")    # segunda leva; o que a nota manda não traduzir fica de fora
# parada sobre desenho, com letra escura (soma de R, G e B abaixo do valor): sai só o traço que não sai do retângulo, e o inglês fica nele
DESENHO = {"DT14_0081": 330}
NOTA = "C:/Windows/Fonts/seguisym.ttf"
MIN_H = 11   # altura mínima de uma maiúscula, em pontos
BORROES = (0, .6, 1, 1.5, 2, 2.5, 3, 4, 5, 6)

# animações: quadros, fundo sem texto e {imagem do TSV: quadro nítido com o mesmo texto}
PARTICULAS = {f"DT13_{i:04}" for i in (*range(202, 213), *range(262, 274))}
ALCANCE = 12   # ed3: um texto só aparece até esta distância do seu quadro nítido
ED3 = [(13, range(202, 275), 274, {212: 213, 224: 225, 236: 237, 248: 249, 260: 261}),
       (14, range(15, 28), 15, {27: 27}), (14, range(28, 65), 28, {40: 40, 52: 52}), (14, range(106, 120), 106, {118: 119}),
       (14, range(120, 134), 120, {132: 133}), (14, range(134, 148), 134, {146: 147}), (14, range(148, 162), 148, {160: 161}),
       (14, range(162, 176), 162, {174: 175}), (14, range(558, 576), 558, {575: 575}), (14, range(576, 594), 576, {593: 593})]
# .mmv do ed5: quadro sem texto; "liso" = fundo de uma cor; "recompoe" = fundo refeito pelos vizinhos (não há quadro limpo)
ED5 = {"sc00_tx1": "liso", "sc00_tx2": "recompoe", "sc00_ggv": 140, "sc00-01t": "liso", "sc01_t_a": "liso", "sc01_t_b": "liso",
       "sc02tx1": -1, "sc02tx2": -1, "sc02tx3": "recompoe",
       "text01": 0, "text02": 29, "text03": 0, "text04": 27, "text05": 17, "text06": 18, "text07": 19, "text08": 29,
       "text09": 0, "text10": 25, "text11": 29, "text12": 0, "text13": 29}
# o texto só está neste trecho do filme (antes e depois a cena é outra)
FAIXA = {"sc00_ggv": range(58, 131)}
# textos em parágrafos ou estrofes: linhas do TSV de cada um, vão entre eles (em entrelinhas), corpo mínimo e máximo, à esquerda
PARAGRAFOS = {
    "ED5_DT07_sc01_t_a_mmv": ([(0, 2), (2, 4), (4, 5), (5, 7)], .5, 12, 18, True),
    "ED5_DT07_sc01_t_b_mmv": ([(0, 3), (3, 5), (5, 7)], .5, 12, 19, True),
    "ED5_DT07_sc02tx2_mmv": ([(0, 1), (1, 2), (2, 3)], 0, 12, 18, True),
    "ED5_DT08_text05_mmv": ([(0, 2)], 0, 11, 16, False),
    "ED5_DT08_text06_mmv": ([(0, 2)], 0, 11, 16, False),
}
ESTROFES = ("DT13_0487", "DT13_0564")   # cada bloco do TSV é uma estrofe
# quebra decidida à mão: (linhas, meio x, meio y, entrelinha em corpos)
FIXAS = {"ED5_DT07_sc00_ggv_mmv": (["All that remained", "upon the land", "was the scar", "of sin."], 272, 108, 1.3),
         "ED5_DT07_sc00-01t_mmv": (["When did", "mankind", "first bear sin?"], None, None, 1.6)}
# entre os enfeites dos títulos de fim de capítulo (DT09/32 a 39) só o meio é texto
ENFEITE = (158, 243)
ENFEITES = {f"ED5_DT09_00{k}": v for k, v in ((33, (144, 233)), (34, (155, 243)), (35, (156, 244)), (36, (162, 250)),
                                             (37, (152, 242)), (38, (155, 243)), (39, (163, 251)))}    # onde os enfeites mudam


def modulo(jogo):
    sys.path.insert(0, str(ROOT / "tools"))
    sys.path.insert(0, str(ROOT / "tools" / jogo))
    spec = importlib.util.spec_from_file_location(f"images_{jogo}", ROOT / "tools" / jogo / "images.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def nome(jogo, imagem):
    if jogo == "ed3":
        pacote, n = imagem.split()
        return f"DT{pacote[6:8]}_{n}"
    if jogo == "ed4":
        pacote, n = imagem.split()[:2]
        return f"{pacote[4:-4]}_{int(n):04}" if n.isdigit() else imagem
    return re.sub(r"[.:]", "_", imagem)


def le_tsv_de(jogo, imagem):
    """Os blocos de uma imagem só, de qualquer tipo."""
    return blocos_tsv(jogo)[imagem]


def le_tsv(jogo):
    """{nome do PNG: [blocos]} só das imagens que têm narração, título ou canção."""
    return {k: v for k, v in blocos_tsv(jogo).items() if any(b["tipo"] in TIPOS + AVISOS and not b["igual"] for b in v)}


def blocos_tsv(jogo):
    rows = csv.DictReader((ROOT / "traducao" / jogo / "imagens.tsv").open(encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE)
    out = {}
    for r in rows:
        b = dict(nome=nome(jogo, r["imagem"]), tipo=r["tipo"], x=int(r["x"]), y=int(r["y"]), w=int(r["largura"]), h=int(r["altura"]),
                 n=r["bloco"], linhas=[s.strip().replace("--", "—") for s in r["inglês"].split("{N}")] if r["inglês"] else [])
        b["igual"] = r["japonês"] == r["inglês"] or b["nome"] not in extra.LATINOS and not re.search("[぀-ヿ一-鿿]", r["japonês"])   # já latino: não mexe
        if b["tipo"] in AVISOS and re.search("não traduzir|desenvolvimento|marca de editor|sobra", r["notas"]) and not b["nome"].startswith("CHR_06"):
            b["igual"] = True
        out.setdefault(b["nome"], []).append(b)
    return out


# ---- pontos

def pre(a):
    """uint8 RGB ou RGBA -> float, com a cor multiplicada pelo alfa."""
    a = a.astype(np.float32)
    if a.shape[2] == 4:
        a[..., :3] *= a[..., 3:] / 255
    return a


def desfaz(a, canais):
    a = np.clip(a, 0, 255)
    if canais == 4:
        al = a[..., 3:]
        a = np.concatenate([np.where(al > 0, a[..., :3] * 255 / np.maximum(al, 1), 0), al], -1)
    return np.clip(a + .5, 0, 255).astype(np.uint8)


def dilata(m, n):
    if not n:
        return m
    return np.asarray(Image.fromarray(m.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(2 * n + 1))) > 0


def borra(a, s):
    if not s:
        return a
    r = int(3 * s + .5)
    k = np.exp(-.5 * (np.arange(-r, r + 1) / s) ** 2)
    k /= k.sum()
    for axis in (0, 1):
        p = np.pad(a, [(r, r) if i == axis else (0, 0) for i in range(a.ndim)])
        n = a.shape[axis]
        a = sum(float(w) * p[(slice(None),) * axis + (slice(i, i + n),)] for i, w in enumerate(k))
    return a


def mediana(a, n=3):
    return np.stack([np.asarray(Image.fromarray(np.clip(a[..., c] / 2 + 128, 0, 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(n)), np.float32) * 2 - 256
                     for c in range(a.shape[2])], -1)


def recompoe(f, m):
    """Refaz os pontos de m pela média dos vizinhos, de fora para dentro."""
    b, falta = f.copy(), m.copy()
    while falta.any():
        soma, n = np.zeros_like(b), np.zeros(m.shape, np.float32)
        for dy, dx in ((0, 1), (1, 0), (0, -1), (-1, 0), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            v = np.roll(~falta, (dy, dx), (0, 1))
            soma += np.roll(b, (dy, dx), (0, 1)) * v[..., None]
            n += v
        novo = falta & (n > 0)
        if not novo.any():
            break
        b[novo] = soma[novo] / n[novo, None]
        falta &= ~novo
    return b


def moda(px):
    c, n = np.unique(px.reshape(-1, px.shape[-1]), axis=0, return_counts=True)
    return c[n.argmax()], n.max() / n.sum()


def aproxima(img, mudou, cores):
    """Troca os pontos mudados pela cor mais próxima entre as dadas."""
    want, inv = np.unique(img[mudou], axis=0, return_inverse=True)
    d = ((want[:, None, :].astype(np.int32) - cores[None].astype(np.int32)) ** 2).sum(-1)
    img[mudou] = cores[d.argmin(1)][inv.ravel()]
    return img


# ---- medir

def caixa(b, blocos, W, H, folga):
    """Retângulo do TSV com folga, sem invadir o dos vizinhos."""
    x0, y0, x1, y1 = b["x"] - folga, b["y"] - folga, b["x"] + b["w"] + folga, b["y"] + b["h"] + folga
    for o in blocos:
        if o is b:
            continue
        lado = o["x"] < b["x"] + b["w"] and b["x"] < o["x"] + o["w"]
        topo = o["y"] < b["y"] + b["h"] and b["y"] < o["y"] + o["h"]
        if lado and o["y"] >= b["y"] + b["h"]:
            y1 = min(y1, (b["y"] + b["h"] + o["y"] + 1) // 2)
        elif lado and o["y"] > b["y"] + b["h"] / 2:     # o retângulo aproximado do TSV engole o vizinho de baixo
            y1 = min(y1, o["y"] - 1)
        if lado and o["y"] + o["h"] <= b["y"]:
            y0 = max(y0, (o["y"] + o["h"] + b["y"]) // 2)
        if topo and o["x"] >= b["x"] + b["w"]:
            x1 = min(x1, (b["x"] + b["w"] + o["x"] + 1) // 2)
        if topo and o["x"] + o["w"] <= b["x"]:
            x0 = max(x0, (o["x"] + o["w"] + b["x"]) // 2)
    return slice(max(y0, 0), min(y1, H)), slice(max(x0, 0), min(x1, W))


def faixas(v, junta=1):
    """Trechos ligados de um vetor de bool; junta os separados por até `junta` pontos."""
    i = np.flatnonzero(v)
    if not len(i):
        return []
    cortes = np.flatnonzero(np.diff(i) > junta + 1)
    return [(int(i[a]), int(i[b]) + 1) for a, b in zip(np.r_[0, cortes + 1], np.r_[cortes, len(i) - 1])]


def linhas_de(m):
    """Máscara do bloco -> [(x0, x1, y0, y1)] por linha; furigana e pingos entram na linha mais próxima."""
    f = faixas(m.any(1))
    if not f:
        return []
    alto = max(b - a for a, b in f)
    grandes = [list(x) for x in f if x[1] - x[0] >= .5 * alto]
    for a, b in (x for x in f if x[1] - x[0] < .5 * alto):
        g = min(grandes, key=lambda g: min(abs(a - g[1]), abs(g[0] - b)))
        if min(abs(a - g[1]), abs(g[0] - b)) <= 3:
            g[0], g[1] = min(g[0], a), max(g[1], b)
    out = []
    for a, b in grandes:
        c = np.flatnonzero(m[a:b].any(0))
        out.append((int(c[0]), int(c[-1]) + 1, a, b))
    return out


def estilo(F, B, m, arte=False):
    """Cor do miolo, cor do contorno/sombra e a força dele a 1, 2 e 3 pontos."""
    d = np.abs(F - B).max(-1)
    soma = F[..., :3].sum(-1)
    claro, escuro = m & (soma > 600) & (d > 80), m & (soma < 150)
    if arte and claro.sum() > .04 * m.sum() and escuro.sum() > .12 * m.sum():   # letra clara com contorno escuro sobre desenho
        return np.median(F[claro], 0), np.median(F[escuro], 0), [.9]
    miolo = m & ~dilata(~m, 1)
    q = (F // 24).astype(np.int32)
    q = sum(q[..., c] * 16 ** c for c in range(F.shape[2]))
    vals, n = np.unique(q[m], return_counts=True)
    bons = [(miolo[m & (q == v)].mean(), np.median(d[m & (q == v)]), v) for v, k in zip(vals, n) if k >= .08 * m.sum()] or [(0, 0, vals[n.argmax()])]
    bons = [x for x in bons if x[1] >= .5 * max(y[1] for y in bons)]           # o brilho em volta, apagado, não é o miolo
    melhor = max(bons, key=lambda x: x[0] * 255 + x[1] * 1.5)[2]   # miolo cheio e que contrasta com o fundo
    fill = np.median(F[m & (q == melhor)], 0)
    fm = m & (np.abs(F - fill).max(-1) < 56)
    aneis = [dilata(fm, k) & ~dilata(fm, k - 1) & m for k in (1, 2, 3)]
    u = fill - B                                        # distância até a mistura fundo-miolo (suavização)
    t = np.clip(((F - B) * u).sum(-1) / np.maximum((u * u).sum(-1), 1), 0, 1)
    longe = np.abs(F - B - t[..., None] * u).max(-1) > 56
    cand = (aneis[0] | aneis[1]) & longe
    if cand.sum() < .15 * max((dilata(fm, 1) & ~fm).sum(), 1):
        forte = m & (d >= np.percentile(d[m], 75))       # sem contorno: a cor cheia do traço, não a média com a suavização
        return np.median(F[forte], 0), None, []
    cor = np.median(F[cand], 0)
    if F.shape[2] == 4:
        cor = cor * 255 / max(cor[3], 1)
        cor[3] = 255
    v = cor - B
    a = np.clip(((F - B) * v).sum(-1) / np.maximum((v * v).sum(-1), 1), 0, 1)
    forcas = []
    for k in (1, 2, 3):
        anel = dilata(fm, k) & ~dilata(fm, k - 1)
        f = float(np.median(a[anel])) if anel.any() else 0
        if f < .15:
            break
        forcas.append(f)
    return fill, cor, forcas


# ---- compor

def fonte(path, size):
    f = ImageFont.truetype(path, size)
    if "sitka" in path.lower():
        f.set_variation_by_name("Text")
    return f


def altura(f):
    return -f.getbbox("H", anchor="ls")[1]


def cabe(path, linhas, largura, avanco, maxh, teto=48, minimo=MIN_H):
    """Maior corpo em que as linhas cabem (largura, passo entre linhas, altura de maiúscula), ou 0."""
    for size in range(teto, 7, -1):
        f = fonte(path, size)
        h = altura(f)
        if h < minimo:
            return 0
        desce = f.getbbox("gjpqy", anchor="ls")[3]
        if h <= maxh and all(f.getlength(s) <= largura for s in linhas) and h + desce <= avanco:
            return size
    return 0


def enche(f, palavras, largura):
    """Quebra por enchimento: cada linha leva o que couber na largura, ou None se uma palavra sozinha não cabe."""
    out = []
    for w in palavras:
        if out and f.getlength(junta := f"{out[-1]} {w}") <= largura:
            out[-1] = junta
        elif f.getlength(w) <= largura:
            out.append(w)
        else:
            return None
    return out


def parte(f, texto, largura):
    """O menor número de linhas que cabe na largura, com a mais larga o menor possível (linhas equilibradas)."""
    palavras = texto.split()
    out = enche(f, palavras, largura)
    lo, hi = 0, int(largura)
    while out and lo + 1 < hi:
        meio = (lo + hi) // 2
        menor = enche(f, palavras, meio)
        if menor and len(menor) == len(out):
            out, hi = menor, meio
        else:
            lo = meio
    return out


def requebra(path, linhas, largura, passo, maxh, kmax=99, teto=48, minimo=MIN_H):
    """Para o que não cabe como está: maior corpo em que o texto cabe quebrado de outro jeito -> (corpo, linhas) ou (0, None).
    Primeiro parte só as linhas compridas; se não der, junta tudo e quebra de novo. passo(k): entrelinha possível com k linhas."""
    for size in range(teto, 7, -1):
        f = fonte(path, size)
        h = altura(f)
        if h < minimo:
            break
        if h > maxh:
            continue
        desce = f.getbbox("gjpqy", anchor="ls")[3]

        for textos in (linhas, [" ".join(linhas)]):
            partes = [parte(f, t, largura) for t in textos]
            if all(partes):
                ls = [x for q in partes for x in q]
                if len(ls) <= kmax and h + desce <= passo(len(ls)):
                    return size, ls
    return 0, None


def reparte(p, k):
    """k linhas no espaço livre do bloco, o mais perto possível do meio do japonês -> (entrelinha, meios)."""
    q = min(p["pref"], (p["base"] - p["topo"]) / k)
    mid = min(max(p["mid"], p["topo"] + k * q / 2), p["base"] - k * q / 2)
    return q, [mid + (i - (k - 1) / 2) * q for i in range(k)]


def plano(b, ls, W, H, topo, base, folha):
    """Onde e com que folga o inglês do bloco vai: posições das linhas e limites. ls: linhas do japonês, em coordenadas da imagem."""
    n = len(b["linhas"])
    jx0, jx1 = min(l[0] for l in ls), max(l[1] for l in ls)
    jy0, jy1 = min(l[2] for l in ls), max(l[3] for l in ls)
    jh = float(np.median([l[3] - l[2] for l in ls]))
    if b["h"] > 3 * b["w"]:                              # japonês em colunas
        jh = float(np.median([b2 - a2 for a2, b2 in b["colunas"]]))
        cx = (jx0 + jx1) / 2
        return dict(vertical=True, W=W, H=H, cx=W / 2 if abs(cx - W / 2) < 8 else cx, cy=(jy0 + jy1) / 2, maxh=max(jh, MIN_H))
    centros = [(l[0] + l[1]) / 2 for l in ls]
    esquerda = len(ls) > 1 and np.std([l[0] for l in ls]) < 3 and (np.std(centros) > 4 or max(l[0] for l in ls) <= 3)
    meios = [(l[2] + l[3]) / 2 for l in ls]
    passo = float(np.median(np.diff(meios))) if len(ls) > 1 else 0
    if n == len(ls) > 2:                                # passo regular: pingos e pontuação tremem o centro
        reta = np.polyval(np.polyfit(range(n), meios, 1), range(n))
        if np.abs(reta - meios).max() < 3:
            meios = list(reta)
    vao = dict(pref=passo or jh * 1.6, mid=(jy0 + jy1) / 2, topo=topo, base=base)
    if n != len(ls):
        passo, meios = reparte(vao, n)
    avanco = passo or max(jh * 1.6, b["h"])
    if folha:                                            # pedaço de folha: o jogo recorta o retângulo
        x0, x1 = max(min(b["x"], jx0) - 1, 0), min(max(b["x"] + b["w"], jx1) + 1, W)
        if b["enfeite"]:
            x0, x1 = b["enfeite"]
        if b["tipo"] == "cancao":
            esquerda, x0 = True, jx0
        cx, largura = (x0 + x1) / 2, x1 - x0 - (4 if b["enfeite"] else 0)
    elif esquerda:
        x0, largura = jx0, W - jx0 - 3
        cx = 0
    else:
        cx = float(np.median(centros))
        cx = W / 2 if abs(cx - W / 2) < 8 else cx
        largura = 2 * min(cx, W - cx) - (10 if W > 100 else 6)
    return dict(vertical=False, esquerda=esquerda, x0=jx0, cx=cx, meios=meios, largura=largura, avanco=avanco, maxh=max(round(jh * .95), MIN_H), W=W, H=H, **vao)


def tamanho(path, b, p):
    """(corpo, giro, linhas, meio de cada linha) que cabem no plano."""
    linhas, n = b["linhas"], len(b["linhas"])
    minimo = p.get("minimo", MIN_H)
    if not p["vertical"]:
        if all(6 <= y <= p["H"] - 6 for y in p["meios"]) and (s := cabe(path, linhas, p["largura"], p["avanco"], p["maxh"], p.get("teto", 48), minimo)):
            return s, False, linhas, p["meios"]
        s, ls = requebra(path, linhas, p["largura"], lambda k: reparte(p, k)[0], p["maxh"], p.get("kmax", 99), p.get("teto", 48), minimo)
        return s, False, ls, ls and reparte(p, len(ls))[1]
    largo = 2 * min(p["cx"], p["W"] - p["cx"]) - 6
    # deitado, centrado na coluna japonesa; girado, o comprimento vai na altura da imagem
    for giro, w, h in ((False, largo, p["H"] - 4), (True, p["H"] - 8, p["W"] - 2)):
        s, ls = cabe(path, linhas, w, h / n, p["maxh"]), linhas
        if not s:
            s, ls = requebra(path, linhas, w, lambda k: h / k, p["maxh"], max(n, 4))
        if s:
            passo = min(h / len(ls), altura(fonte(path, s)) * 1.9)
            alto = p["W"] if giro else p["H"]
            mid = p["W"] - p["cx"] if giro else p["cy"]
            mid = min(max(mid, len(ls) * passo / 2 + 1), alto - len(ls) * passo / 2 - 1)
            return s, giro, ls, [mid + (i - (len(ls) - 1) / 2) * passo for i in range(len(ls))]
    return 0, False, None, None


def cobertura(path, q, size):
    """Imagem em tons de cinza (0 a 1) com o texto inglês no lugar."""
    p, giro = q["p"], q["giro"]
    f = fonte(path, size)
    h = altura(f)
    W, H = (p["H"], p["W"]) if giro else (p["W"], p["H"])
    im = Image.new("L", (W, H))
    d = ImageDraw.Draw(im)
    for s, y in zip(q["linhas"], q["meios"]):
        larg = f.getlength(s)
        if not p["vertical"] and p["esquerda"]:
            x = p["x0"]
        else:
            x = min(max((W / 2 if giro else p["cx"]) - larg / 2, 1), W - larg - 1)
        if s.startswith("♪"):                             # a nota do Palatino vira uma bolinha neste corpo
            nota = ImageFont.truetype(NOTA, size)
            d.text((round(x), round(y + h / 2)), "♪", 255, nota, anchor="ls")
            x, s = x + f.getlength("♪"), s[1:]
        d.text((round(x), round(y + h / 2)), s, 255, f, anchor="ls")
    if giro:
        im = im.rotate(-90, expand=True)
    return np.asarray(im, np.float32) / 255


def pinta_texto(img, cov, est):
    fill, cor, forcas = est
    if forcas:
        al = np.zeros(cov.shape, np.float32)
        base = Image.fromarray((cov * 255).astype(np.uint8))
        for k, f in enumerate(forcas, 1):
            al = np.maximum(al, f * np.asarray(base.filter(ImageFilter.MaxFilter(2 * k + 1)), np.float32) / 255)
        img = img * (1 - al[..., None]) + cor * al[..., None]
    return img * (1 - cov[..., None]) + fill * cov[..., None]


BRANCO_PRETO = (np.array((255, 255, 255), np.float32), np.zeros(3, np.float32), [1, .45])


# ---- tarefas: cada uma é um fundo, páginas com texto e, nas animações, os quadros

def tarefas(jogo, mod, tsv):
    """-> [dict(nome, paginas={imagem do TSV: matriz}, fundo, quadros={nome do PNG: matriz}, cores, folha)]"""
    todos = mod.LISTA | getattr(mod, "EXTRAS", {})
    dados = {}

    def ver(n):
        f, k = todos[n]
        if f not in dados:
            dados[f] = (mod.GAME / f).read_bytes()
        return mod.ver(dados[f], k)

    feitos, out = set(), []
    for n in tsv:
        if extra.especial(n):
            out.append(dict(nome=n, especial=extra.especial(n), paginas={n: ver(n)}))
            feitos.add(n)
    if jogo == "ed3":
        for k, faixa, bg, pags in ED3:
            pags = {f"DT{k:02}_{a:04}": f"DT{k:02}_{z:04}" for a, z in pags.items() if f"DT{k:02}_{a:04}" in tsv}
            if pags:
                quadros = {f"DT{k:02}_{i:04}": ver(f"DT{k:02}_{i:04}") for i in faixa}
                out.append(dict(nome=list(pags)[0], paginas={a: quadros[z] for a, z in pags.items()}, fundo=ver(f"DT{k:02}_{bg:04}"), quadros=quadros, onde=[int(z[-4:]) for z in pags.values()]))
                feitos |= set(pags)
    for n, blocos in tsv.items():
        if n in feitos:
            continue
        if n not in todos:
            out.append(dict(nome=n, erro="não há gravação para este arquivo"))
            continue
        if jogo == "ed5" and n.endswith("_mmv"):
            item = todos[n][1][1]
            if todos[n][0] not in dados:
                dados[todos[n][0]] = (mod.GAME / todos[n][0]).read_bytes()
            raw = dict(mod.index(dados[todos[n][0]]))[item]
            fr = [np.asarray(x.convert("RGB")) for x in mod.mmv(raw)]
            key = n[len("ED5_DT07_"):-len("_mmv")]
            bg = ED5.get(key)
            if bg is None:
                out.append(dict(nome=n, erro="animação sem fundo definido"))
                continue
            ref = fr[bg] if isinstance(bg, int) else np.broadcast_to(moda(fr[len(fr) // 2])[0], fr[0].shape)
            peso = [((x.astype(int) - ref) ** 2).sum() for x in fr]     # o quadrado premia o nítido sobre o borrado
            if not isinstance(bg, int):                  # as faíscas do sc00-01t pesam mais que o texto: olha só os blocos
                sl = [caixa(b, blocos, fr[0].shape[1], fr[0].shape[0], 2) for b in blocos]
                peso = [sum(((x[s].astype(int) - ref[s]) ** 2).sum() for s in sl) for x in fr]
                if key == "sc00-01t":
                    peso = peso[:len(fr) // 2]
            faixa = FAIXA.get(key, range(len(fr)))
            peso = [x if i in faixa else 0 for i, x in enumerate(peso)]
            if len(blocos) > 1:
                half = len(fr) // 2
                pags = {f"{n}#{blocos[0]['n']}": fr[int(np.argmax(peso[:half]))], f"{n}#{blocos[1]['n']}": fr[half + int(np.argmax(peso[half:]))]}
            else:
                pags = {n: fr[int(np.argmax(peso))]}
            out.append(dict(nome=n, paginas=pags, fundo=fr[bg] if isinstance(bg, int) else bg,
                            quadros={f"{n}_q{i:03}": x for i, x in enumerate(fr) if i in faixa}, cores=np.unique(np.concatenate([x.reshape(-1, 3)[::1] for x in fr]), axis=0)))
        else:
            im = ver(n)
            f, k = todos[n]
            janelas = mod.blocos(dados[f], k) if k in getattr(mod, "JANELAS", {}) and k[1] != 660 else None
            out.append(dict(nome=n, paginas={n: im}, fundo=None, quadros=None, janelas=janelas,
                            folha=n.startswith("ED5_DT02") or n in ("CHR_0660",) or n.startswith("ED5_DT09_003")))
    return out


def prepara(t, tsv, path):
    """Mede cada página: fundo, máscara, estilo e plano de cada bloco. Devolve os problemas."""
    ruins = []
    t["info"] = {}
    for pn, F8 in t["paginas"].items():
        n, _, so = pn.partition("#")
        blocos = [b for b in tsv[n] if not so or b["n"] == so]
        H, W, C = F8.shape
        F = pre(F8)
        fundo = t["fundo"]
        caixas = []
        for b in blocos:
            b["enfeite"] = ENFEITES.get(n, ENFEITE) if n.startswith("ED5_DT09_003") and b["n"] == "2" else None
            sl = caixa(b, blocos, W, H, 1 if t.get("folha") else 6)
            if n.startswith("ED5_DT09_003") and b["n"] in ("2", "3", "4"):   # os traços passam um pouco do retângulo
                sl = caixa(b, blocos, W, H, 12 if b["n"] == "4" else 4)[0], caixa(b, blocos, W, H, 12)[1] if b["n"] == "4" else sl[1]
            if b["enfeite"]:
                sl = sl[0], slice(*b["enfeite"])
            if n in DESENHO:                              # o manuscrito passa um pouco do retângulo aproximado
                sl = caixa(b, blocos, W, H, 44 if n == "DT21_0001" else 12)
            if n.startswith("ED5_DT02_05"):              # cartão de capítulo: o contorno passa 3 pontos do retângulo
                sl = caixa(b, blocos, W, H, 4)[0], caixa(b, blocos, W, H, 18)[1]
            if n == "CHR_0660":                          # o japonês passa do retângulo: apaga a linha toda da folha
                sl = caixa(b, blocos, W, H, 4)[0], slice(0, W)
            if n == "EFFECT_0044" and b["tipo"] == "outro":   # cronologia: o "B.G." começa antes do retângulo
                sl = sl[0], slice(6, sl[1].stop)
            caixas.append(sl)
        if n in DESENHO:
            tinta = F[..., :3].sum(-1) < DESENHO[n]
            m = np.zeros((H, W), bool)
            for sl in caixas:
                m[sl] = True
            fora = tinta & ~m                            # o que está ligado a traço de fora do retângulo é desenho
            while (mais := dilata(fora, 1) & tinta).sum() > fora.sum():
                fora = mais
            B = recompoe(F, dilata(tinta & m & ~fora, 2) & ~dilata(fora, 1))
        elif isinstance(fundo, np.ndarray):
            B = pre(fundo)
        elif fundo == "recompoe":
            lum = F[..., :3].sum(-1)
            m = np.zeros((H, W), bool)
            for sl in caixas:
                m[sl] |= np.abs(lum[sl] - np.median(lum[sl])) > 60
            B = recompoe(F, dilata(m, 3))
        else:                                            # a cor de fundo é a dos retângulos, não a da folha vazia
            dentro = np.concatenate([F8[sl].reshape(-1, C) for sl in caixas])
            cor, parte = (moda(dentro)[0], 1) if C == 4 else moda(F8)     # com alfa: o fundo do bloco, transparente ou preto cheio
            if C == 3 and (dentro == cor).all(-1).mean() < .1:
                cor, parte = moda(dentro)
            if parte < .25 and not t.get("folha"):
                ruins.append((n, "-", "fundo com desenho e sem quadro limpo"))
                continue
            B = np.broadcast_to(pre(cor[None, None])[0, 0], F.shape).copy()
        dif = np.abs(F - B).max(-1) > 24
        mascara, planos = np.zeros((H, W), bool), []
        for b, sl in zip(blocos, caixas):
            if b["igual"] or b["tipo"] not in TIPOS + AVISOS:
                continue
            if t["fundo"] is None and C == 3 and not t.get("folha") and n not in DESENHO:   # parada: a moldura do bloco tem de ser da cor do fundo
                if (np.abs(F - B).max(-1)[caixa(b, blocos, W, H, 3)] < 6).mean() < .12:   # quase sem fundo exato = desenho
                    ruins.append((n, b["n"], "fundo com desenho: não dá para apagar limpo"))
                    continue
            m = np.zeros((H, W), bool)
            m[sl] = dif[sl]
            if t.get("folha") and sl[1].start >= 24:      # fio que entra no retângulo vindo de fora é enfeite
                x0 = sl[1].start
                fio = np.flatnonzero(dif[:, x0 - 24:x0 + 1].all(1))
                if n.startswith("ED5_DT02_05"):          # o fio passa por trás do japonês: continua com a cor da esquerda
                    B = B.copy()
                    for y in fio[(fio >= sl[0].start) & (fio < sl[0].stop)]:
                        fim = int(np.flatnonzero(dif[y])[-1]) + 1
                        B[y, x0:fim] = F[y, x0 - 12]
                        m[y, x0:fim] = True
                else:
                    m[fio] = False
            # linha que entra só pela folga, toda acima ou abaixo do retângulo, é do vizinho (ex.: o copyright sob o título)
            todas = faixas(m.any(1))
            fora = [(a, z) for a, z in todas if z <= b["y"] or a >= b["y"] + b["h"]]
            if len(fora) < len(todas):
                for a, z in fora:
                    m[a:z] = False
            ls = linhas_de(m[sl])
            if not ls:
                ruins.append((n, b["n"], "não achei o japonês no retângulo"))
                continue
            ls = [(x0 + sl[1].start, x1 + sl[1].start, y0 + sl[0].start, y1 + sl[0].start) for x0, x1, y0, y1 in ls]
            mascara |= m
            if not b["linhas"]:
                planos.append(dict(b=b, m=m))
                continue
            b["colunas"] = faixas(m.any(0), 2) or [(0, W)]
            b["colunas"] = [c for c in b["colunas"] if c[1] - c[0] >= .5 * max(d - a for a, d in b["colunas"])]
            folha = (t.get("folha") or b["tipo"] == "botao") and not (n.startswith("ED5_DT09_003") and b["n"] == "1")   # a narração do fim de capítulo tem o preto todo
            # espaço livre em cima e embaixo do japonês: linhas só de fundo, até a metade do vão para o bloco vizinho
            alto, baixo = (b["y"], b["y"] + b["h"]) if folha else (1, H - 1)
            for o in blocos:
                if o is not b and o["x"] < b["x"] + b["w"] and b["x"] < o["x"] + o["w"]:
                    if o["y"] + o["h"] / 2 < b["y"]:
                        alto = max(alto, (o["y"] + o["h"] + b["y"]) // 2)
                    elif o["y"] > b["y"] + b["h"] / 2:
                        baixo = min(baixo, (b["y"] + b["h"] + o["y"]) // 2)
            sujo = (dif & ~m).any(1)
            topo, base = min(l[2] for l in ls), max(l[3] for l in ls)
            while topo > alto and not sujo[topo - 1]:
                topo -= 1
            while base < baixo and not sujo[base]:
                base += 1
            p = plano(b, ls, W, H, topo, base, folha)
            if n in DESENHO:                             # deitado, dentro do retângulo, para não cobrir o desenho
                maxh = max(min(p["maxh"], 34), MIN_H)
                p = dict(vertical=False, esquerda=False, cx=b["x"] + b["w"] / 2, largura=b["w"] + (0 if b["w"] > 100 else 24), maxh=maxh, pref=maxh * 1.6,
                         mid=b["y"] + b["h"] / 2, topo=b["y"], base=b["y"] + b["h"], W=W, H=H)
                dx, larg = DESVIO.get((n, b["n"]), (0, p["largura"]))
                p.update(cx=p["cx"] + dx, largura=larg)
                p["avanco"], p["meios"] = reparte(p, len(b["linhas"]))
            if n == "EFFECT_0044" and b["tipo"] == "outro":   # tabela: tudo alinhado à esquerda, como o original
                abaixo = [o["y"] for o in blocos if o["y"] > b["y"]]              # os retângulos do TSV se sobrepõem: vale o começo do seguinte
                fundo_da_linha = b["y"] + 2 * b["h"] if b["n"] == "52" else min(b["y"] + b["h"], *abaixo, H)   # a última tem o preto livre embaixo
                p.update(esquerda=True, x0=7, largura=W - 9, topo=b["y"], base=fundo_da_linha, mid=b["y"] + b["h"] / 2, pref=22)
                p["avanco"], p["meios"] = reparte(p, len(b["linhas"]))
            if (n.startswith("DT13_02") or n.startswith("CHR") and n != "CHR_0660") and not p["vertical"]:     # até a altura do kanji, entrelinha >= 1,25
                p.update(maxh=p["maxh"] + 2, teto=int(p["avanco"] / 1.25))
                if n.startswith("CHR"):                        # título a no máximo 90% da largura
                    p["largura"] = min(p["largura"], int(.9 * W)) if b["tipo"] == "titulo" else W - 8
            if n.startswith("ED5_DT09_003") and b["n"] == "1":    # resumo do capítulo: tudo à esquerda, como o original
                texto = junta_curtas(b["linhas"])
                longa = max(fonte(path, 16).getlength(x) for x in texto)
                b["linhas"] = texto
                p.update(esquerda=True, x0=max(min(p["x0"], int(W - longa - 4)), 2))
                p.update(largura=W - p["x0"] - 2, topo=0, base=20 * len(texto), mid=10 * len(texto), pref=20, kmax=len(texto))
                p["avanco"], p["meios"] = reparte(p, len(texto))   # o jogo recorta a imagem em faixas de 20 pontos, uma por linha
            if t.get("janelas"):                          # uma janela do jogo por linha: não pode quebrar em mais
                p["kmax"] = len(b["linhas"])
            size, giro, linhas, meios = tamanho(path, b, p)
            for menor in (MIN_H - 1, MIN_H - 2):         # fonte larga (Sitka): antes letra menor do que imagem sem sair
                if size:
                    break
                p["minimo"] = menor
                size, giro, linhas, meios = tamanho(path, b, p)
            if not size:
                ruins.append((n, b["n"], f"não cabe com maiúscula de {MIN_H} px ({b['tipo']}, {int(p.get('largura', p['H']))} x {int(p.get('base', p['W']) - p.get('topo', 0))}): " + " / ".join(b["linhas"])))
                continue
            jh = p["maxh"]
            fam = (n if n.startswith("CHR") else "DT13_02" if n.startswith("DT13_02") else re.sub(r"\d*(_mmv|_bmp)?$", "", n), "narracao" if b["tipo"] == "outro" and n.startswith("CHR") else b["tipo"], 0 if n.startswith(("CHR", "DT13_02", "EFFECT_0044")) or jh < 18 else 1 if jh < 24 else 2)
            if "minimo" in p and not t.get("janelas"):   # a letra menor de um bloco não encolhe os outros
                fam = (n, b["n"])
            planos.append(dict(b=b, m=m, p=p, size=size, giro=giro, linhas=linhas, meios=meios, fam=fam, est=(np.full(C, 255, np.float32), None, []) if n == "EFFECT_0044" and b["tipo"] == "outro" else BRANCO_PRETO if n.startswith("ED5_DT08") else estilo(F, B, m, bool((B - B[0, 0]).any()))))   # tabela: branco, sem contorno
        if n == "CHR_0660" and planos:                    # o japonês sai cortado nas linhas 1 e 2: um estilo só, o da primeira
            for q in planos[1:]:
                if "est" in q:
                    q["est"] = planos[0]["est"]
        arruma(path, n, planos, W, H)
        if t.get("janelas"):
            encaixa(path, n, planos, t["janelas"])
        t["info"][pn] = dict(F=F, B=B, planos=planos, mascara=mascara, C=C)
    return ruins


def junta_curtas(linhas):
    """Sem linha de uma ou duas palavras no meio: entra na seguinte e as duas são repartidas."""
    out = list(linhas)
    i = 1
    while i < len(out) - 1:
        if len(out[i].split()) <= 2:
            tudo = f"{out[i]} {out[i + 1]}"
            palavras = tudo.split()
            corte = min(range(3, len(palavras) - 2), key=lambda k: abs(len(" ".join(palavras[:k])) - len(tudo) / 2), default=0)
            out[i:i + 2] = [tudo] if len(tudo) <= 46 or not corte else [" ".join(palavras[:corte]), " ".join(palavras[corte:])]
        i += 1
    return out


def encaixa(path, n, planos, janelas):
    """ED4: cada linha inteira dentro da janela de texto que o jogo desenha; o corpo, se preciso, desce por igual."""
    qs = [q for q in planos if "p" in q]
    def mede(size):
        f = fonte(path, size)
        return altura(f), f.getbbox("gjpqy", anchor="ls")[3]
    donas = [[min(janelas, key=lambda j: abs((j[0] + j[1]) / 2 - y)) for y in q["meios"]] for q in qs]
    usadas = [j for d in donas for j in d]
    assert len(usadas) == len(set(usadas)), (n, "duas linhas na mesma janela", usadas)
    corta = 0
    while any(sum(mede(q["size"] - corta)) > y1 - y0 - 6 for q, d in zip(qs, donas) for y0, y1 in d):
        corta += 1
    for q, d in zip(qs, donas):
        q["size"] -= corta
        h, desce = mede(q["size"])
        q["meios"] = [y0 + (y1 - y0 - h - desce) // 2 + h / 2 for y0, y1 in d]


def arruma(path, n, planos, W, H):
    """Refaz à mão o lugar das linhas de quem tem parágrafos, estrofes ou quebra decidida."""
    qs = [q for q in planos if "p" in q]
    if not qs:
        return
    def poe(q, linhas, meios, size, esquerda, cx, x0):
        q.update(linhas=linhas, meios=meios, size=size, giro=False, fam=(n, q["b"]["n"]))
        q["p"] = dict(vertical=False, esquerda=esquerda, cx=cx, x0=x0, W=W, H=H)
    if n in FIXAS:
        linhas, cx, cy, passo = FIXAS[n]
        q = qs[0]
        cx = cx if cx is not None else q["p"]["cx"]
        cy = cy if cy is not None else q["p"]["cy"]
        size = min(q["size"], 17)
        larga = max(fonte(path, size).getlength(x) for x in linhas)
        cx = min(max(cx, larga / 2 + 2), W - larga / 2 - 2)
        q["b"]["linhas"] = linhas
        poe(q, linhas, [cy + (i - (len(linhas) - 1) / 2) * passo * size for i in range(len(linhas))], size, False, cx, 0)
        if n.endswith("ggv_mmv"):                        # sombra suave sobre a rocha clara
            q["est"] = (q["est"][0], np.zeros_like(q["est"][0]), [.75, .5, .25])
        if n.endswith("01t_mmv"):                        # a letra fina some perto do traço grosso do japonês: engrossa e clareia
            fill = np.minimum(q["est"][0] * 1.25, 255)
            q["est"] = (fill, fill, [.4])
        return
    if n in PARAGRAFOS or n in ESTROFES:
        if n in PARAGRAFOS:
            grupos, vao, piso, teto, esquerda = PARAGRAFOS[n]
            unidades = [[" ".join(qs[0]["b"]["linhas"][a:z])] for a, z in grupos]
            if n.startswith("ED5_DT08"):
                unidades = [list(qs[0]["b"]["linhas"])]
            donos = [qs[0]] * len(unidades)
            x0, largura = (qs[0]["p"].get("x0", 4), None) if esquerda else (0, W - 4)
            largura = largura or W - x0 - 4
            topo, base, folga = 1, H - 1, 1.15 if not n.startswith("ED5_DT08") else 1.0
        else:
            vao, piso, teto, esquerda, x0, largura, folga = 1, 16, 19, True, 1, W - 2, 1.25
            unidades = [list(q["b"]["linhas"]) for q in qs]
            donos = qs
            topo, base = min(q["b"]["y"] for q in qs), min(max(q["b"]["y"] + q["b"]["h"] for q in qs), H)
        for size in range(teto, piso - 2, -1):
            f = fonte(path, size)
            for juntas in (False, True):
                grupos = [[x for u in ([" ".join(us)] if juntas else us) for x in (parte(f, u, largura) or [u] * 99)] for us in unidades]
                total = sum(map(len, grupos)) + vao * (len(grupos) - 1)
                if total * size * folga <= base - topo:
                    break
            else:
                continue
            break
        passo = min((base - topo) / total, size * 1.5)
        y = (topo + base - total * passo) / 2
        lugares = {}
        for q, ls in zip(donos, grupos):
            ms = [y + (i + .5) * passo for i in range(len(ls))]
            y += (len(ls) + vao) * passo
            v = lugares.setdefault(id(q), (q, [], []))
            v[1].extend(ls)
            v[2].extend(ms)
        cx = W / 2
        for q, ls, ms in lugares.values():
            poe(q, ls, ms, size, esquerda, cx, x0)


def desenha_pagina(i, path, corpos):
    """-> (F - B original, F - B novo, máscaras). Só o que é texto entra nas camadas."""
    F, B = i["F"], i["B"]
    novo, velho, cov_todo = F.copy(), np.zeros(F.shape[:2], bool), np.zeros(F.shape[:2], bool)
    for q in i["planos"]:
        velho |= dilata(q["m"], 2)
    novo[velho] = B[velho]
    for q in i["planos"]:
        if "p" not in q:
            continue
        cov = cobertura(path, q, corpos[q["fam"]])
        novo = pinta_texto(novo, cov, q["est"])
        cov_todo |= dilata(cov > 0, len(q["est"][2]))
    D = np.where(velho[..., None], F - B, 0)
    E = np.where((velho | cov_todo)[..., None], novo - B, 0)
    return D, E, velho, cov_todo, novo


def anima(quadro, B, camadas, memo, ativas, particulas):
    """memo: os borrões das camadas, iguais para todos os quadros. Quadro com o texto novo: mede força e borrão de cada camada no original e repete."""
    erro = quadro - B
    U = np.zeros(erro.shape[:2], bool)
    velho_t = np.zeros(erro.shape[:2], bool)
    for D, E, velho, cov in (camadas[i] for i in ativas):
        U |= dilata(velho | cov, 4)
        velho_t |= velho
    if not ativas:
        return quadro, 0.0
    alvo = erro[U].ravel()
    escolha = [0] * len(ativas)

    def inteira(i, s, qual=0):
        chave = "inteira", i, s, qual
        if chave not in memo:
            memo[chave] = borra(camadas[i][qual], BORROES[s])
        return memo[chave]

    def base(i, s):
        chave = i, s, tuple(ativas)                       # o recorte U depende das camadas ativas
        if chave not in memo:
            memo[chave] = inteira(i, s)[U].ravel()
        return memo[chave]

    def ajusta(esc, passo=3):                             # a busca do borrão olha um ponto em cada três
        A = np.stack([base(i, s)[::passo] for i, s in zip(ativas, esc)], 1)
        y = alvo[::passo]
        peso = np.ones(len(y), np.float32)
        for _ in range(3):                                # pesos caem onde há partícula ou estrela
            ativos = list(range(len(esc)))
            a = np.zeros(len(esc))
            while ativos:
                M = A[:, ativos]
                x = np.linalg.lstsq((M * peso[:, None]).T @ M, (M * peso[:, None]).T @ y, rcond=None)[0]
                if (x >= 0).all():
                    a[ativos] = x
                    break
                ativos.pop(int(x.argmin()))
            resto = np.abs(y - A @ a)
            peso = 1 / (1 + (resto / 24) ** 2)
        return np.minimum(a, 1.15), float(np.minimum(resto, 80).mean())

    presentes = [i for i, x in enumerate(ajusta(escolha)[0]) if x > .02]
    for _ in range(2):
        for i in presentes:
            escolha[i] = min(range(len(BORROES)), key=lambda s: ajusta(escolha[:i] + [s] + escolha[i + 1:])[1])
    a, err = ajusta(escolha, 1)
    a = a.astype(np.float32)
    if a.max() < .04:                                     # sem texto neste quadro: fica como está
        return quadro, err
    velho_s = sum(x * inteira(i, s) for x, i, s in zip(a, ativas, escolha))
    novo_s = sum(x * inteira(i, s, 1) for x, i, s in zip(a, ativas, escolha))
    r = erro - velho_s
    liso = not (B - B[0, 0]).any()
    if particulas:                                       # o que sobra, grosso e forte é partícula; o resto é japonês
        claro = Image.fromarray(np.clip(r.max(-1), 0, 255).astype(np.uint8)).filter(ImageFilter.MinFilter(3)).filter(ImageFilter.MaxFilter(5))
        claro = np.asarray(claro, np.float32)[..., None]
        fora = np.where(dilata(velho_t, 12)[..., None], np.where(claro > 48, np.minimum(np.maximum(r, 0), claro), 0), r)
        out = B + novo_s + fora
        sat = (quadro.min(-1) > 235) & (np.abs(velho_s).max(-1) < 190)
        out[sat] = quadro[sat]
    elif liso:
        out = B + novo_s
    else:                                                # a arte que muda fora do texto fica; sob o japonês, vem dos vizinhos
        out = B + novo_s + recompoe(r, dilata(velho_t, 2) | dilata(np.abs(velho_s).max(-1) > 4, 3))
    return np.where(U[..., None], out, quadro), err


def roda(jogo, path, saida, so=(), quieto=False):
    mod = modulo(jogo)
    tsv = le_tsv(jogo)
    ts = tarefas(jogo, mod, tsv)                         # mede todas, para o corpo da família não depender do que se pediu
    ruins, corpos = [], {}
    for t in ts:
        if "erro" in t:
            ruins.append((t["nome"], "-", t["erro"]))
            continue
        if "especial" in t:
            continue
        ruins += prepara(t, tsv, path)
    for t in ts:
        for i in t.get("info", {}).values():
            for q in i["planos"]:
                if "p" in q:
                    corpos[q["fam"]] = min(corpos.get(q["fam"], 99), q["size"])
    saida.mkdir(parents=True, exist_ok=True)
    feitas, giros = [], []
    for t in [t for t in ts if not so or set(so) & {t["nome"], *t.get("paginas", {})}]:
        if "especial" in t:
            (pn, F8), = t["paginas"].items()
            img = t["especial"](F8, tsv[pn], path, dilata, recompoe)
            mudou = (img != F8).any(-1)
            if jogo != "ed4":
                img = aproxima(img, mudou, np.unique(F8.reshape(-1, F8.shape[2]), axis=0))
            Image.fromarray(img).save(saida / f"{pn}.png")
            feitas.append(pn)
            continue
        if "erro" in t or not t["info"] or len(t["info"]) != len(t["paginas"]):
            continue
        nomes = {pn.partition("#")[0] for pn in t["paginas"]}
        falhou = {r[0] for r in ruins}
        if nomes & falhou:                               # imagem com um bloco sem solução não sai pela metade
            continue
        paginas = {pn: desenha_pagina(i, path, corpos) for pn, i in t["info"].items()}
        for pn, i in t["info"].items():
            giros += [f"VERTICAL {pn}: coluna -> {'girado 90 graus' if q['giro'] else 'horizontal'}" for q in i["planos"] if "p" in q and q["p"]["vertical"]]
            giros += [f"REQUEBRADO {pn} bloco {q['b']['n']}: " + " / ".join(q["linhas"]) for q in i["planos"] if "p" in q and list(q["linhas"]) != q["b"]["linhas"]]
        C = next(iter(t["info"].values()))["C"]
        if t["quadros"] is None:
            (pn, (D, E, velho, cov, novo)), = paginas.items()
            F8, F = t["paginas"][pn], t["info"][pn]["F"]
            mudou = np.abs(novo - F).max(-1) > 0
            img = np.where(mudou[..., None], desfaz(novo, C), F8)
            if jogo == "ed4":                            # RGB555; o alfa fica como está
                v = (img[..., :3].astype(np.uint32) * 31 + 127) // 255
                img[..., :3] = np.where(mudou[..., None], v * 255 // 31, img[..., :3])
            else:
                img = aproxima(img, mudou, np.unique(F8.reshape(-1, C), axis=0))
            Image.fromarray(img).save(saida / f"{pn}.png")
            feitas.append(pn)
            continue
        B = next(iter(t["info"].values()))["B"]
        camadas = [p[:4] for p in paginas.values()]
        erros, memo = [], {}
        for qn, q8 in t["quadros"].items():
            q = pre(q8)
            i = int(qn[-4:]) if jogo == "ed3" else 0
            ativas = [k for k, f in enumerate(t.get("onde", ())) if abs(i - f) <= ALCANCE] if jogo == "ed3" else list(range(len(camadas)))
            novo, err = anima(q, B, camadas, memo, ativas, qn in PARTICULAS)
            erros.append(err)
            mudou = np.abs(novo - q).max(-1) > 1
            if not mudou.any():
                continue
            img = np.where(mudou[..., None], desfaz(novo, C), q8)
            img = aproxima(img, mudou, t["cores"] if "cores" in t else np.unique(q8.reshape(-1, C), axis=0))
            Image.fromarray(img).save(saida / f"{qn}.png")
        feitas += sorted(nomes)
        if not quieto:
            print(f"{t['nome']}: {len(t['quadros'])} quadros, erro do ajuste médio {np.mean(erros):.1f}, pior {max(erros):.1f}")
    if not quieto:
        for x in giros:
            print(x)
        for n, b, motivo in ruins:
            print(f"NÃO {n} bloco {b}: {motivo}")
        for k, v in sorted(corpos.items()):
            print(f"corpo {k}: {v}")
        print(f"{jogo}: {len(set(feitas))} de {len(tsv)} imagens feitas em {saida}")
    return feitas, ruins


def teste():
    """Apaga um 'japonês' inventado num fundo liso e num animado e confere o resultado."""
    B = np.zeros((60, 200, 3), np.float32)
    F = B.copy()
    F[20:33, 60:140] = 255
    b = dict(nome="t", tipo="narracao", x=58, y=18, w=84, h=17, n="1", linhas=["Hi"], igual=False)
    t = dict(nome="t", paginas={"t": F.astype(np.uint8)}, fundo=None, quadros=None)
    assert not prepara(t, {"t": [b]}, FONTE)
    q = t["info"]["t"]["planos"][0]
    D, E, velho, cov, novo = desenha_pagina(t["info"]["t"], FONTE, {q["fam"]: q["size"]})
    assert novo[20:33, 60:64].max() == 0 and novo.max() == 255          # japonês apagado, inglês desenhado
    assert altura(fonte(FONTE, q["size"])) >= MIN_H
    meio, _ = anima(B + .5 * borra(D, 1), B, [(D, E, velho, cov)], {}, [0], False)      # a meio do aparecer
    assert np.abs(meio - .5 * borra(E, 1)).max() < 40
    with tempfile.TemporaryDirectory() as d:
        Image.fromarray(desfaz(meio, 3)).save(Path(d) / "a.png")
    print("teste ok")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("jogo", choices=["ed3", "ed4", "ed5", "teste"])
    ap.add_argument("imagem", nargs="*")
    ap.add_argument("--fonte", default=FONTE)
    ap.add_argument("--saida", type=Path)
    a = ap.parse_intermixed_args()
    if a.jogo == "teste":
        teste()
    else:
        roda(a.jogo, a.fonte, a.saida or ROOT / "work" / "tmp" / "desenha" / a.jogo, a.imagem)
