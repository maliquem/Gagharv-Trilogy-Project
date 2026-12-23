"""Mapas: apaga só o nome, refaz o terreno embaixo e escreve o nome inglês do TSV. Em seco.

py -X utf8 tools/desenha_mapa.py  ->  work/tmp/desenha/mapas/<imagem>.png e <imagem>_folha.png (antes e depois)
"""
import csv

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import desenha as D

SAIDA = D.ROOT / "work" / "tmp" / "desenha" / "mapas"
FONTE = {"ed3": "C:/Windows/Fonts/palab.ttf", "ed4": "C:/Windows/Fonts/palai.ttf", "ed5": "C:/Windows/Fonts/palai.ttf"}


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


def troca(a, b, fonte):
    """Um nome: caixa do TSV em a; b traz o inglês. Muda a no lugar."""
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


def main():
    SAIDA.mkdir(parents=True, exist_ok=True)
    for jogo in ("ed3", "ed4", "ed5"):
        linhas = csv.DictReader((D.ROOT / "traducao" / jogo / "imagens.tsv").open(encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE)
        grupos = {}
        for r in linhas:
            if r["tipo"] == "mapa" and r["japonês"] != r["inglês"] and "latino: igual" not in r["notas"]:
                grupos.setdefault(r["imagem"], []).append(r)
        for nome, blocos in grupos.items():
            arq, antes = imagem(jogo, nome)
            a = antes.copy()
            if arq == "ED5_DT09_0018":                   # o mapa escurecido é o mesmo reduzido a 640x480; o TSV traz as caixas do cheio
                blocos = [dict(b, x=int(int(b["x"]) * 640 / 820), largura=int(int(b["largura"]) * 640 / 820),
                               y=int(int(b["y"]) * 480 / 576), altura=int(int(b["altura"]) * 480 / 576)) for b in blocos]
            falhas = [b["inglês"] for b in blocos if not troca(a, b, FONTE[jogo])]
            Image.fromarray(a).save(SAIDA / f"{arq}.png")
            lado = antes.shape[1] <= antes.shape[0] * 1.2
            folha = np.concatenate([antes, np.full((antes.shape[0], 8, 3) if lado else (8, antes.shape[1], 3), (110, 0, 110), np.uint8), a], 1 if lado else 0)
            Image.fromarray(folha).save(SAIDA / f"{arq}_folha.png")
            mudou = (a != antes).any(-1)
            for b in blocos:
                x, y, w, h = (int(b[k]) for k in ("x", "y", "largura", "altura"))
                mudou[max(y - 14, 0):y + h + 14, max(x - w // 2 - 14, 0):x + w * 3 // 2 + 14] = False
            print(arq, len(blocos), "nomes", "sem tinta: " + ", ".join(falhas) if falhas else "", "| pontos mudados longe dos nomes:", int(mudou.sum()))


if __name__ == "__main__":
    main()
