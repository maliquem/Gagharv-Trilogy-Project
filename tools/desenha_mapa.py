"""Mapas: apaga só o nome, refaz o terreno embaixo e escreve o nome inglês do TSV. Em seco.

py -X utf8 tools/desenha_mapa.py  ->  work/tmp/desenha/mapas/<imagem>.png e <imagem>_folha.png (antes e depois)
"""
import csv

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import desenha as D

TRACOS = []   # cada nome escrito, para tools/arte.py repetir em tamanho maior
SAIDA = D.ROOT / "work" / "tmp" / "desenha" / "mapas"
FONTE = {"ed3": "C:/Windows/Fonts/timesbd.ttf", "ed4": "C:/Windows/Fonts/palai.ttf", "ed5": "C:/Windows/Fonts/palabi.ttf"}


def imagem(jogo, nome):
    """-> (nome do PNG, matriz RGB)."""
    pacote, n = nome.replace(":", " ").split(" ", 1)
    if jogo == "ed4":
        mod = D.modulo(jogo)
        a = mod.ver((mod.GAME / "LIB/SYSTEM.DAT").read_bytes(), ("LIB/SYSTEM.DAT", int(n)))
        return f"SYSTEM_{int(n):04}", a[..., :3]
    if jogo == "ed3":
        arq = f"DT{pacote[6:8]}_{n[:4]}" + ("_mapa" if "+" in n else "")
        return arq, np.asarray(Image.open(D.ROOT / "work/img/ed3" / f"{arq}.png").convert("RGB"))
    arq = f"{pacote}_{n}"
    return arq, np.asarray(Image.open(D.ROOT / "work/tmp/ed5/img" / f"{arq}.png").convert("RGB"))


def letras(velho, texto):
    """Um nome do III, 16 pontos de alto, com as cores, o contorno e o lugar das letras japonesas (31 = transparente)."""
    w = velho.shape[1]
    letra = velho != 31
    miolo = letra.copy()
    for eixo, passo in ((0, 1), (0, -1), (1, 1), (1, -1)):
        miolo &= np.roll(letra, passo, eixo)
    borda = int(np.bincount(velho[letra & ~miolo]).argmax())
    cheio = int(np.bincount(velho[miolo if miolo.any() else letra]).argmax())
    linhas = np.flatnonzero(letra.any(1))
    meio = (linhas[0] + linhas[-1] + 1) / 2
    for fonte, size in ((f, s) for s in (13, 12, 11) for f in ("tahomabd", "tahoma")):
        f = ImageFont.truetype(f"C:/Windows/Fonts/{fonte}.ttf", size)
        l, topo, direita, base = f.getbbox(texto, mode="1")
        if direita - l <= w - 2:
            break
    cov = Image.new("L", (direita - l, 16))
    d = ImageDraw.Draw(cov)
    d.fontmode = "1"
    d.text((-l, min(max(round(meio - (topo + base) / 2), 1 - topo), 15 - base)), texto, 255, f)
    if cov.width > w - 2:                                # nome comprido: aperta só na largura
        cov = cov.resize((w - 2, 16), Image.BOX).point(lambda v: 255 if v > 96 else 0)
    tinta = np.zeros((16, w), bool)
    x0 = (w - cov.width) // 2
    tinta[:, x0:x0 + cov.width] = np.asarray(cov) > 0
    TRACOS.append(dict(texto=texto, fonte=f.path, size=size, x=x0 - l * min(1, (w - 2) / (direita - l)), aperta=min(1, (w - 2) / (direita - l)), y=min(max(round(meio - (topo + base) / 2), 1 - topo), 15 - base),
                       borda=borda, cheio=cheio))
    novo = np.full((16, w), 31)
    novo[D.dilata(tinta, 1)] = borda
    novo[tinta] = cheio
    return novo


# nomes que ocupam menos células que o japonês: cada célula pede uma peça, e nestes capítulos não há peça livre
CELULAS = {0: {"Laguna": 3, "Arude": 2, "Deane": 2, "Neeri": 2, "Tegra": 2, "Ragpick": 3}, 4: {"Sifur": 3, "Haizen": 3, "Oldos": 3}}


def mapa_ed3(k):
    """Capítulo k do III -> (PNG das faixas para o gravador, mapa antes, mapa depois, nomes)."""
    mod = D.modulo("ed3")
    a = next(c[1] for c in mod.CHAPTERS if c[0] == k)
    dado = (mod.GAME / f"ED3_DT{k:02}.DAT").read_bytes()
    key = ("nomes", k)
    faixa = mod.faixas_nomes(dado, k)
    nomes = mod.caixas(k)
    for i, (x, y, w, jp, en) in enumerate(nomes):
        n = CELULAS.get(k, {}).get(en, w)
        linha, de = faixa[16 * i:16 * i + 16, :16 * w], (w - n) // 2
        novo = letras(linha[:, 16 * de:16 * (de + n)].astype(int), en)
        linha[:] = 31
        linha[:, 16 * de:16 * (de + n)] = novo
    png = mod.paleta_nomes()[faixa]
    novo = mod.poe(dado, key, png, False)
    assert (mod.ver(novo, key) == png).all()

    def mostra(data):
        (_, b, _), _, d, mapa, cm, _ = mod.capitulo(data, k)
        return mod.render(mapa.tobytes(), d[b], cm.tobytes())
    return f"DT{k:02}_{a:04}_nomes", png, mostra(dado), mostra(novo), nomes


def troca(a, b, fonte):
    """Um nome: caixa do TSV em a; b traz o inglês. Muda a no lugar."""
    if b["japonês"].isascii():
        return latino(a, b, fonte, not b["imagem"].startswith("ED3"))     # pelo jogo: a fonte é a da escolha
    x, y, w, h = (int(b[k]) for k in ("x", "y", "largura", "altura"))
    H, W = a.shape[:2]
    x0, y0, x1, y1 = max(x - 12, 0), max(y - 12, 0), min(x + w + 12, W), min(y + h + 12, H)
    F = a[y0:y1, x0:x1].astype(np.float32)
    dentro = np.zeros(F.shape[:2], bool)
    dentro[max(y - 2 - y0, 0):y + h + 2 - y0, max(x - 2 - x0, 0):x + w + 2 - x0] = True
    med = np.asarray(Image.fromarray(F.astype(np.uint8)).filter(ImageFilter.MedianFilter(9)), np.float32)
    dif = np.abs(F - med).max(-1)
    m = dentro & (dif > max(8, .35 * np.percentile(dif[dentro], 97)))
    if m.sum() < 8:
        return False
    apaga = D.dilata(m, 2) & D.dilata(dentro, 1)
    B = D.recompoe(F, apaga)
    grao = F - D.borra(F, 1.5)                           # o grão do papel vem do pedaço limpo logo acima ou abaixo
    teto = np.percentile(np.abs(grao[~apaga]), 75)       # sem isto, o traço vizinho viajaria junto com o grão
    grao = np.clip(grao, -teto, teto)
    for passo in (h + 5, -h - 5, 2 * h + 8, -2 * h - 8):
        limpo = apaga & ~np.roll(apaga, passo, 0)
        B[limpo] += np.roll(grao, passo, 0)[limpo]
        apaga = apaga & ~limpo
    if b["japonês"].isascii():                           # nome em latim: a cor cheia do traço, sem contorno
        claro = F.sum(-1)
        est = np.median(F[m & (claro <= np.percentile(claro[m], 30))], 0), None, []
    else:
        est = D.estilo(F, B, m, True)
    texto = b["inglês"].replace("{N}", " ")
    if b["japonês"].replace("{N}", "").isupper():
        texto = texto.upper()
    pal = texto.split()
    if h > 2 * w:                                        # nome em pé: uma letra por linha
        texto, alto = "\n".join(texto.replace(" ", "")), h / len(texto.replace(" ", ""))
    else:
        n = b["japonês"].count("{N}") + 1
        if n > 1 and len(pal) > 1:
            texto = " ".join(pal[:-1]) + "\n" + pal[-1]
        alto = h / n
    # o corpo sai da altura da caixa, igual para nomes do mesmo tamanho; só encolhe se passar muito da largura
    for size in range(round(alto * 1.05), 7, -1):
        f = ImageFont.truetype(fonte, size)
        l, t, r, s = ImageDraw.Draw(Image.new("L", (1, 1))).multiline_textbbox((0, 0), texto, f, align="center", spacing=0)
        if r - l <= max(w * 1.3, 30):
            break
    vizinho = lambda xa, xb: int((dif[max(y - y0, 0):y + h - y0, max(xa - x0, 0):max(xb - x0, 0)] > 40).sum())
    esq, dir_ = vizinho(x - 12, x - 2), vizinho(x + w + 2, x + w + 12)
    cx = x + (r - l) / 2 if esq > dir_ + 6 else x + w - (r - l) / 2 if dir_ > esq + 6 else x + w / 2    # cresce para longe do ícone
    cx = min(max(cx, (r - l) / 2 + 2), W - (r - l) / 2 - 2)
    cov = Image.new("L", (W, H))
    ImageDraw.Draw(cov).multiline_text((round(cx - (l + r) / 2), round(y + h / 2 - (t + s) / 2)), texto, 255, f, align="center", spacing=0)
    a[y0:y1, x0:x1] = np.clip(B + .5, 0, 255)            # o texto vai na imagem inteira: o nome pode passar da caixa
    cov = np.asarray(cov, np.float32) / 255
    a[:] = np.clip(D.pinta_texto(a.astype(np.float32), cov, est) + .5, 0, 255)
    return True


def pedacos(m):
    """Os pedaços ligados (8 vizinhos) de uma máscara, como listas de pontos."""
    resta = {(int(y), int(x)) for y, x in zip(*np.nonzero(m))}
    while resta:
        fila = [resta.pop()]
        for y, x in fila:
            for q in [(y + i, x + j) for i in (-1, 0, 1) for j in (-1, 0, 1)]:
                if q in resta:
                    resta.remove(q)
                    fila.append(q)
        yield fila


def latino(a, b, fonte, liso):
    """Nome em latim sobre outro em latim: tira só a tinta do nome (cor cheia, letra inteira dentro da caixa), repõe o fundo
    com pontos vizinhos (mantém o pontilhado) e escreve na mesma cor, altura e linha de base."""
    x, y, w, h = (int(b[k]) for k in ("x", "y", "largura", "altura"))
    linha = b["japonês"].count("{N}") + 1
    velho = b["japonês"].split("{N}")[0]
    if b["japonês"].replace("{N}", " ").upper() == b["inglês"].replace("{N}", " ").upper():
        return True                                                       # só mudariam as maiúsculas: fica o original
    H, W = a.shape[:2]
    x0, y0, x1, y1 = max(x - 16, 0), max(y - 8, 0), min(x + w + 16, W), min(y + h + 8, H)
    F = a[y0:y1, x0:x1].astype(int)
    caixa = np.zeros(F.shape[:2], bool)
    caixa[max(y - 2 - y0, 0):y + h + 2 - y0, max(x - 2 - x0, 0):x + w + 2 - x0] = True
    lum = F.sum(-1)
    escuro, fundo = np.percentile(lum[caixa], 6), np.median(lum[caixa])
    tinta = np.median(F[caixa & (lum <= escuro)], 0)
    perto = (lum < escuro + (fundo - escuro) * (.55 if liso else .4))
    if not liso:                                                          # III: aguada com manchas escuras; a letra é o que fica
        local = np.asarray(Image.fromarray((lum // 3).astype(np.uint8)).filter(ImageFilter.MedianFilter(9)), int) * 3
        perto = (lum < escuro + 30) & (local - lum > 8)                       # a tinta é quase preta, e mais escura que o que está em volta
        tinta = np.median(F[caixa & perto], 0)
    m = np.zeros(F.shape[:2], bool)
    for p in pedacos(perto):
        if len(p) > 2 and sum(caixa[q] for q in p) > .8 * len(p):
            m[tuple(np.array(p).T)] = True
    if not liso and m.sum() < .6 * (perto & caixa).sum():
        m = perto & caixa                                                 # letra encostada em estrada não passa no filtro acima
    if m.sum() < 8:
        return False
    soma = m.sum(1)
    linhas = np.flatnonzero(soma >= max(2, soma.max() * .15))             # topo das maiúsculas e linha de base
    topo, base = linhas[0], linhas[-1] + 1
    m[topo:base] |= (perto & caixa)[topo:base]                            # letra encostada no traço do mapa
    ys, xs = np.nonzero(m)
    passo = h / linha
    if linha > 1:
        base = topo + int(np.flatnonzero(soma[topo:topo + int(passo) + 1] >= max(2, soma.max() * .15))[-1]) + 1
    texto = b["inglês"].replace("{N}", " ")
    if velho.isupper():
        texto = texto.upper()
    partes = texto.split() if linha > 1 else [texto]
    partes = partes[:linha - 1] + [" ".join(partes[linha - 1:])] if len(partes) > linha else partes
    apaga = D.dilata(m, 2 if liso else 1) & ~(perto & ~m)                  # ícone e costa ficam
    rng, B, falta = np.random.default_rng(7), F.copy(), apaga.copy()
    bom = ~apaga & ~perto & (lum < fundo + (fundo - escuro) * .9)          # estrada clara não vira fundo; os pontos claros do pontilhado ficam
    if not liso:                                                          # III: média em volta e o pontilhado de 4 em 4 ao lado
        B = D.recompoe(F.astype(np.float32), apaga)
        grao = F - D.borra(F.astype(np.float32), 1.5)
        grao = np.clip(grao, -(teto := np.percentile(np.abs(grao[~apaga]), 70)), teto)
        resta = apaga.copy()
        for d in (16, -16, 24, -24, 32, -32):
            limpo = resta & ~np.roll(apaga, d, 0)
            B[limpo] += np.roll(grao, d, 0)[limpo]
            resta = resta & ~limpo
        B, falta = np.clip(B + .5, 0, 255).astype(int), falta & False
    while falta.any():
        antes = bom.copy()
        for i, j in zip(*np.nonzero(falta)):
            for r, p in ((1, 4), (2, 4), (4, 4), (3, 1), (12, 1)):        # de 4 em 4 o pontilhado ordenado não muda
                q = [(u, v) for u, v in zip(i + p * rng.integers(-r, r + 1, 12), j + p * rng.integers(-r, r + 1, 12))
                     if 0 <= u < F.shape[0] and 0 <= v < F.shape[1] and antes[u, v]]
                if q:
                    B[i, j] = B[q[0]]
                    bom[i, j], falta[i, j] = True, False
                    break
    a[y0:y1, x0:x1] = B
    escrito = []
    TRACOS.append(dict(canto=(x0, y0), fundo=B.copy(), apaga=apaga, tinta=tinta, fonte=fonte, escrito=escrito))
    E = 4 if liso else 1

    def medida(size, t):
        f = ImageFont.truetype(fonte, size * E)
        return f, f.getbbox(t, anchor="ls")
    size = min(range(8, 60), key=lambda n: abs(-medida(n, "H" + velho[0])[1][1] / E - (base - topo) * (1 if velho.isupper() else 1.08)))
    if linha == 1:                                                       # a largura confere a altura (traco do mapa engana)
        larga = lambda n: medida(n, velho)[1]
        size = min(size, min(range(8, 60), key=lambda n: abs((larga(n)[2] - larga(n)[0]) / E - (xs.max() + 1 - xs.min()))))
    f = medida(size, "H")[0]
    ex0, ex1 = x0 + xs.min(), x0 + xs.max() + 1
    lado = lambda xa, xb: int(perto[topo:base, max(xa - x0, 0):max(xb - x0, 0)].sum())
    esq, dir_ = lado(ex0 - 10, ex0 - 1), lado(ex1 + 1, ex1 + 10)
    escura = D.dilata(a.sum(-1) < escuro + (fundo - escuro) * .4, 2)

    def desenha(f, partes, linhas_, passo):
        cov = Image.new("L", (W * E, H * E))
        d = ImageDraw.Draw(cov)
        d.fontmode = "L" if liso else "1"
        largo = 0
        escrito.clear()
        for i, parte in enumerate(partes):
            l, t, r, s_ = f.getbbox(parte, anchor="ls")
            larg = (r - l) / E
            largo = max(largo, larg)
            cx = ex0 if esq > dir_ + 4 else ex1 - larg if dir_ > esq + 4 else (ex0 + ex1 - larg) / 2
            cx = min(max(cx, 2), W - larg - 2)
            pe = y0 + base + round((i + (linhas_ - len(partes)) / 2) * passo)
            d.text((round(cx * E) - l, pe * E), parte, 255, f, anchor="ls")
            escrito.append((round(cx * E) / E - l / E, pe, parte, f.size / E))
        cov = cov.resize((W, H), Image.BOX) if liso else cov
        bate = largo > (ex1 - ex0) * 1.2 and int(((np.asarray(cov) > 127) & escura).sum()) > 6
        return cov, bate
    cov, bate = desenha(f, partes, linha, passo)
    if bate and linha == 1 and " " in texto:                              # bate num vizinho: a primeira palavra sobe
        cov, bate = desenha(f, texto.split(" ", 1), 0, size * 1.0)
    while bate and size > 9:
        size -= 1
        cov, bate = desenha(medida(size, "H")[0], partes, linha, passo)
    cov = (np.asarray(cov, np.float32) / 255)[..., None] ** .6
    a[:] = np.clip(a + (tinta - a) * cov + .5, 0, 255)
    return True


def main(destino=lambda jogo: SAIDA.parent / jogo):
    """destino(jogo): a pasta que o gravador lê; as folhas de conferência vão sempre para SAIDA."""
    SAIDA.mkdir(parents=True, exist_ok=True)
    ruins = []
    for jogo in ("ed3", "ed4", "ed5"):
        linhas = csv.DictReader((D.ROOT / "traducao" / jogo / "imagens.tsv").open(encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE)
        grupos = {}
        for r in linhas:
            if r["tipo"] == "mapa" and r["japonês"] != r["inglês"] and "latino: igual" not in r["notas"]:
                grupos.setdefault(r["imagem"], []).append(r)
        for nome, blocos in grupos.items():
            if jogo == "ed3" and "+" in nome:
                k = int(nome[6:8])
                arq, png, antes, depois, nomes = mapa_ed3(k)
                gray = D.modulo("ed3").GRAY
                destino("ed3").mkdir(parents=True, exist_ok=True)
                Image.fromarray(png).save(destino("ed3") / f"{arq}.png")
                # o mapa inteiro que o jogo usa: o rolo do pergaminho (em cima) e o mapa aberto (embaixo)
                corte = lambda m: Image.fromarray(gray[m[640:1280, 1024:2048]])
                folha = Image.new("RGB", (2056, 640), (110, 0, 110))
                folha.paste(corte(antes), (0, 0))
                folha.paste(corte(depois), (1032, 0))
                corte(depois).save(SAIDA / f"{arq}.png")
                folha.save(SAIDA / f"{arq}_folha.png")
                m = antes != depois
                m[:640], m[:, :1024], m[1280:] = False, False, False      # o jogo mostra só este pedaço
                for x, y, w, _, _ in nomes:
                    m[y * 16:y * 16 + 16, x * 16:(x + w) * 16] = False
                copias = sorted({(int(q) * 16, int(p) * 16) for p, q in zip(*np.nonzero(m.reshape(-1, 16, 128, 16).any((1, 3))))})
                print(arq, "; ".join(f"{n[3]} -> {n[4]}" for n in nomes), "| células mudadas fora dos nomes (cópias):", len(copias))
                continue
            arq, antes = imagem(jogo, nome)
            a = antes.copy()
            if arq == "ED5_DT09_0018":                   # o mapa escurecido é o mesmo reduzido a 640x480; o TSV traz as caixas do cheio
                blocos = [dict(b, x=int(int(b["x"]) * 640 / 820), largura=int(int(b["largura"]) * 640 / 820),
                               y=int(int(b["y"]) * 480 / 576), altura=int(int(b["altura"]) * 480 / 576)) for b in blocos]
            falhas = [b["inglês"] for b in blocos if not troca(a, b, FONTE[jogo])]
            ruins += [f"{arq}: mapa sem tinta para {f}" for f in falhas]
            Image.fromarray(a).save(SAIDA / f"{arq}.png")
            destino(jogo).mkdir(parents=True, exist_ok=True)
            Image.fromarray(a).save(destino(jogo) / f"{arq}.png")
            lado = antes.shape[1] <= antes.shape[0] * 1.2
            folha = np.concatenate([antes, np.full((antes.shape[0], 8, 3) if lado else (8, antes.shape[1], 3), (110, 0, 110), np.uint8), a], 1 if lado else 0)
            Image.fromarray(folha).save(SAIDA / f"{arq}_folha.png")
            mudou = (a != antes).any(-1)
            for b in blocos:
                x, y, w, h = (int(b[k]) for k in ("x", "y", "largura", "altura"))
                mudou[max(y - 14, 0):y + h + 14, max(x - w // 2 - 14, 0):x + w * 3 // 2 + 14] = False
            print(arq, len(blocos), "nomes", "sem tinta: " + ", ".join(falhas) if falhas else "", "| pontos mudados longe dos nomes:", int(mudou.sum()))
    return ruins


if __name__ == "__main__":
    main()
