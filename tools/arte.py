"""Pinturas ampliadas dos jogos: junta tudo no GAGART.DAT, que a DLL lê ao lado do programa (runtime/common/art.h). Pode rodar de novo a qualquer hora.

python -X utf8 tools/arte.py [ed3|ed4|ed5 ...]  ->  work/arte/<jogo>/GAGART.DAT e cópia em work/teste/<jogo>. Rodar depois do tools/junta.py: os pontos são os do jogo já em inglês
    --folhas   também grava work/arte/<jogo>/<imagem>.png (o ampliado de cada arte que tem letra em inglês), para olhar
Origem: C:/src/Arte 2D para upscale/Legend of Heroes <n>. Vale ampliadas/ (Gemini) se existir; senão, ampliadas_janai/. Chegou arte nova: rodar este programa e o tools/pacote.py.
A letra em inglês não é ampliada: apaga-se o nome original no ampliado e escreve-se o inglês no tamanho final, com o mesmo traço do desenha_logo.py e do desenha_mapa.py.
No fim, confere cada arte: reduzida ao tamanho do jogo, tem de ser a imagem que o jogo mostra.
"""
import csv
import io
import json
import re
import shutil
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import desenha
import desenha_logo
import desenha_mapa
import imagens
import lbdat

ROOT = Path(__file__).resolve().parents[1]
ARTE = Path("C:/src/Arte 2D para upscale")
JOGOS = {"ed3": "Legend of Heroes III", "ed4": "Legend of Heroes IV", "ed5": "Legend of Heroes V"}
_FILME = "cena em movimento, e só um dos quadros foi ampliado: em alta piscaria"
# arte que não serve, e o motivo. Contado em todos os quadros de cada animação, 2026-12-24
FORA = dict.fromkeys(("DT07_s2c00000", "DT07_sc01a", "DT07_sc01_ttl_a", "DT07_sc01_ttl_b", "DT07_sc03_04_a", "DT07_sc03_04_b"), _FILME)
FORA["DT09_0042"] = "o jogo não mostra esta tela, e a moldura dela é a do mapa, que já vai em MOLDURAS"
FORA["DT09_0031"] = "chefe da última batalha: boneco em pixel, com partes que o jogo desenha por cima; ficava um remendo de dois estilos"
VALE_A_ANTIGA = {                                        # a do Gemini saiu pior que a do JaNai; olhado em 2026-12-24 e 25
    "DT14_0102": "a do Gemini tem 1,56x e é mais borrada que o 3x do JaNai",
    "DT07_scrl01": "a do Gemini tem contorno verde e roxo em volta da árvore e na linha do morro",
    "DT07_scrl02": "a do Gemini tem traço a tinta no morro do fundo, que no original é desfocado, e destoa do morro do meio",
    "DT07_sc00_ggv": "as duas do Gemini põem um paredão na sombra lisa da esquerda e cortam reto em cima e embaixo, onde o original some no preto; o jogo só mostra o meio",
    "DT07_sc00_ar1": "a do Gemini põe contorno e pedras na figura, que no original é desfocada",
}
BEIRA = {                                                # o Gemini pintou por cima da beira: até tantos pontos dela vale a do JaNai, a partir do segundo número a dele
    "DT13_1037": (4, 28),                                # moldura preta
    "DT13_0496": (12, 64), "DT13_0573": (12, 64),        # narração: a beira se desfaz no fundo da tela; sem isso, corte reto
}
FORA["DT09_0041"] = "vale a moldura do título, a mesma pintura (MOLDURAS)"
# molduras em volta do jogo, com os lados até 32:9 (tools/moldura.py): o ampliado de cada uma. A do título do V o jogo mostra sem o logotipo
MOLDURAS = {"DT15_0000": "ed3_mapa", "DT15_0001": "ed3_batalha", "SYSTEM_0000": "ed4_mapa", "SYSTEM_0004": "ed4_titulo", "DT09_0016": "ed5_titulo", "DT09_0017": "ed5_mapa",
            "DT07_s1_frm_m": "ed5_abertura1", "DT07_s1_frm_s": "ed5_abertura1_dentro", "DT07_s2_frm_m": "ed5_abertura2"}
PAINEIS = [(15, 37, 531, 359)]                           # na folha da batalha do III, peças que o jogo recorta: na tela, ali é o jogo
SOMA = {"DT09_0018": 192, "DT09_0016": 192, "DT09_0017": 192}  # o que o jogo soma a cada ponto ao desenhar
MINIMO = {"DT09_0016": 640 * 480 * 6 // 10, "SYSTEM_0004": 640 * 480 * 6 // 10} # pontos à vista: pedaços dela estão na moldura do mapa / botões no título
VERSAO = desenha_logo.VERSOES[0]                         # logotipo A, decisão dela, 2026-12-23
PAINEL = "C:/Windows/Fonts/pala.ttf"                     # traducao/escolha.json
ENTRADA = struct.Struct("<3I3i4I")


def rgb555(v):
    return (np.stack([v >> 10 & 31, v >> 5 & 31, v & 31], -1).astype(np.uint32) * 255 // 31).astype(np.uint8)


def origens(jogo):
    with (ARTE / JOGOS[jogo] / "indice.tsv").open(encoding="utf-8-sig") as f:
        return {r["arquivo"]: r["origem"] for r in csv.DictReader(f, delimiter="\t")}


def pontos(jogo, mod, pasta, nome, origem):
    """Os pontos da arte como o jogo os tem: índice da paleta; no IV, a cor."""
    un = lambda arq, i: lbdat.unpack(imagens.entradas(dados(pasta / arq))[i])[0]

    def caixa(b, tipo=np.uint8):
        w, h = struct.unpack_from("<2I", b)
        return np.frombuffer(b, tipo, w * h, 8).reshape(h, w)
    if jogo == "ed4":
        pacote, n = nome.split("_")
        return caixa(un(f"LIB/{pacote}.DAT", int(n)), "<u2")
    k = int(nome[2:4])
    arq = f"{jogo.upper()}_DT{k:02}.DAT"
    if jogo == "ed3":
        n = int(nome[5:9])
        if nome.endswith("_mapa"):                       # o recorte exportado: a parte do pergaminho que o jogo mostra
            partes = next(c[1:] for c in mod.CHAPTERS if c[0] == k)
            return mod.render(*(un(arq, i) for i in partes))[976:1264, 1216:1920]
        if k != 15:
            return caixa(un(arq, n))
        w, h = (768, 512) if n > 1 else (640, 480)
        return np.frombuffer(un(arq, n), np.uint8, w * h).reshape(h, w)
    if k == 9:
        e = imagens.entradas(dados(pasta / arq))[int(nome[5:9])]
        return caixa(lbdat.unpack(e[lbdat.unpack(e)[1]:])[0])
    item, tipo = re.search(r"item (\S+?)\.(bmp|mmv)", origem).groups()
    b = dict(mod.index(dados(pasta / arq)))[f"{item}.{tipo}"]
    if tipo == "bmp":
        return np.frombuffer(b, np.uint8)[imagens.bmp(b)[0]]
    quadro = int(re.search(r"quadro (\d+)", origem)[1])
    return np.asarray(next(f for i, f in enumerate(mod.mmv(b)) if i == quadro))


_dados = {}


def dados(p):
    if p not in _dados:
        _dados.clear()                                   # um arquivo por vez: são grandes
        _dados[p] = p.read_bytes()
    return _dados[p]


# ---------------------------------------------------------------- a letra em inglês, no tamanho do ampliado
def cresce(a, w, h):
    """Matriz (h, w) ou (h, w, 3), de 0 a 255, em outro tamanho."""
    a = np.asarray(a, np.float32)
    canais = [np.asarray(Image.fromarray(a[..., c]).resize((w, h), Image.BICUBIC)) for c in range(a.shape[2])] if a.ndim == 3 else [np.asarray(Image.fromarray(a).resize((w, h), Image.BICUBIC))]
    return np.stack(canais, -1) if a.ndim == 3 else canais[0]


def poe_fundo(g, fundo, onde, canto, K, grao=False):
    """Põe em g o fundo refeito (do tamanho do jogo) nos pontos marcados, com a borda macia. grao: com a trama da pintura, tirada do pedaço limpo ao lado."""
    h, w = onde.shape
    m = Image.fromarray(np.uint8(desenha.dilata(onde, 1)) * 255).resize((w * K, h * K), Image.NEAREST).filter(ImageFilter.GaussianBlur(K / 2))
    m = np.asarray(m, np.float32)[..., None] / 255
    x, y = canto[0] * K, canto[1] * K
    p = g[y:y + h * K, x:x + w * K]
    novo = cresce(fundo, w * K, h * K)
    if grao:
        macia_ = lambda v: np.asarray(Image.fromarray(np.uint8(np.clip(v, 0, 255))).filter(ImageFilter.GaussianBlur(K)), np.float32)
        novo, trama, resta = macia_(novo), p - macia_(p), m[..., 0] > 0
        teto = np.percentile(np.abs(trama[~resta]), 80)  # sem isto, o traço vizinho viria junto
        for passo in (16, -16, 24, -24, 32, -32):        # de 8 em 8 pontos o pontilhado do original se repete
            for eixo in (0, 1):
                limpo = resta & ~np.roll(m[..., 0] > 0, passo * K, eixo)
                novo[limpo] += np.clip(np.roll(trama, passo * K, eixo)[limpo], -teto, teto)
                resta = resta & ~limpo
    p[:] = p * (1 - m) + novo * m


def logotipo(jogo, nome, g, K, prontas):
    """O mesmo desenha_logo.aplica, em K vezes o tamanho."""
    itens = desenha_logo.JOGOS[jogo][1]
    k = next(i for i, x in enumerate(itens) if x[0] == nome)
    t = {}
    desenha_logo.aplica(jogo, k, VERSAO, t)
    x0, y0, x1, y1 = t["caixa"]
    antes = desenha_logo.quadro(jogo, nome).astype(np.float32)
    velha = np.abs(antes - t["fundo"]).max(-1) > 3
    if t["preserva"]:
        a, b, c, d = t["preserva"]
        velha[b:d, a:c] = False
    limpo = itens[k][3]
    fonte = prontas.get(limpo[0]) if isinstance(limpo, tuple) else None
    if fonte is not None and len(limpo) == 3:            # o fundo sem letra é outra pintura já ampliada
        H, W = velha.shape
        dx, dy = limpo[1:]
        f = Image.fromarray(fonte).resize((desenha_logo.quadro(jogo, limpo[0]).shape[1] * K, desenha_logo.quadro(jogo, limpo[0]).shape[0] * K), Image.LANCZOS)
        f = np.asarray(f.crop((dx * K, dy * K, (dx + W) * K, (dy + H) * K)), np.float32)
        if H - y1 > 16:
            f[y1 * K:] = g[y1 * K:]                      # embaixo do nome há outra linha, que fica
        g[:] = f
    else:
        poe_fundo(g, t["fundo"], velha, (0, 0), K)
    c = np.zeros(((y1 - y0) * K, (x1 - x0) * K), np.float32)
    c[:t["alto"] * K] = desenha_logo.letras(t["linhas"], x1 - x0, t["alto"], VERSAO, K)
    p = g[y0 * K:y1 * K, x0 * K:x1 * K]
    dentro = c > .4
    if t["aneis"]:                                       # contorno e brilho: a cor do original a cada distância
        raios = sorted(t["aneis"])
        soma, m = np.zeros_like(p), dentro
        for r in range(1, raios[-1] * K + 1):
            maior = np.asarray(Image.fromarray(m).filter(ImageFilter.MaxFilter(3)))
            if r % 2:                                    # um passo em cruz, um em quadrado: cantos redondos
                cruz = m.copy()
                for eixo, passo in ((0, 1), (0, -1), (1, 1), (1, -1)):
                    cruz |= np.roll(m, passo, eixo)
                maior = maior & cruz
            novo = maior & ~m
            soma[novo] = [np.interp((r - .5) / K + .5, raios, [t["aneis"][q][i] for q in raios]) for i in range(3)]
            m = maior
        soma[dentro] = t["aneis"][raios[0]]
        macio = Image.fromarray(np.uint8(np.clip(soma / 2 + 128, 0, 255))).filter(ImageFilter.GaussianBlur(K / 3))
        p += np.asarray(macio, np.float32) * 2 - 256
        np.clip(p, 0, 255, out=p)
    p[:] = p * (1 - c[..., None]) + cresce(t["tinta"], p.shape[1], p.shape[0]) * c[..., None]


def escreve(g, K, fonte, size, x, y, texto, cor, forca=1, ancora="ls", aperta=1, contorno=None):
    """x, y e size em pontos do jogo; aperta: só na largura."""
    f = ImageFont.truetype(fonte, round(size * K))
    l, t, r, b = f.getbbox(texto, anchor=ancora)
    s = K if contorno is not None else 0
    im = Image.new("L", (r - l + 2 * s + 2, b - t + 2 * s + 2))

    def cobre(grosso):
        im.paste(0, (0, 0, *im.size))
        ImageDraw.Draw(im).text((s + 1 - l, s + 1 - t), texto, 255, f, anchor=ancora, stroke_width=grosso)
        return (np.asarray(im.resize((max(1, round(im.width * aperta)), im.height), Image.LANCZOS) if aperta < 1 else im, np.float32) / 255) ** forca
    for grosso, tinta in ([(s, contorno)] if s else []) + [(0, cor)]:
        c = cobre(grosso)
        px, py = round(x * K + (l - s - 1) * aperta), round(y * K) + t - s - 1
        y0, x0 = max(0, py), max(0, px)
        p = g[y0:py + c.shape[0], x0:px + c.shape[1]]
        c = c[y0 - py:, x0 - px:][:p.shape[0], :p.shape[1], None]
        p[:] = p * (1 - c) + np.asarray(tinta, np.float32) * c


def nomes_latinos(jogo, linhas, nome, g, K):
    """Mapa do mundo: os nomes trocados pelo desenha_mapa.latino. Os que não mudaram são desenho da Falcom e ficam os da pintura."""
    arq, antes = desenha_mapa.imagem(jogo, nome)
    a = antes.copy()
    blocos = [r for r in linhas if r["imagem"] == nome and r["tipo"] == "mapa" and r["japonês"] != r["inglês"] and "latino: igual" not in r["notas"]]
    if arq == "ED5_DT09_0018":
        blocos = [dict(b, x=int(int(b["x"]) * 640 / 820), largura=int(int(b["largura"]) * 640 / 820), y=int(int(b["y"]) * 480 / 576), altura=int(int(b["altura"]) * 480 / 576)) for b in blocos]
    desenha_mapa.TRACOS.clear()
    for b in blocos:
        desenha_mapa.troca(a, b, PAINEL)
    for t in desenha_mapa.TRACOS:
        ordem = slice(None, None, -1 if jogo == "ed5" else 1)      # os dois mapas do V estão no DT09: ver "trocado", em monta
        poe_fundo(g, t["fundo"][..., ordem], t["apaga"], t["canto"], K, jogo == "ed3")
        for x, y, texto, size in t["escrito"]:
            escreve(g, K, t["fonte"], size, x, y, texto, t["tinta"][ordem], .8)


def nomes_do_capitulo(nome, g, K, velho, novo, pal):
    """III, mapa em pergaminho: faixas de 16 pontos, em casas de 16, com o terreno por baixo."""
    k = int(nome[2:4])
    desenha_mapa.TRACOS.clear()
    *_, nomes = desenha_mapa.mapa_ed3(k)
    limpo, letra = pal[velho].astype(np.float32), velho != novo
    for (x, y, w, _, _), t in zip(nomes, desenha_mapa.TRACOS):      # onde as duas têm letra não se vê o terreno
        px, py = x * 16 - 1216, y * 16 - 976
        if 0 <= px < velho.shape[1] and 0 <= py < velho.shape[0]:
            f = np.s_[py:py + 16, px:px + 16 * w]
            letra[f] |= np.isin(velho[f], (t["borda"], t["cheio"]))
    limpo = desenha.recompoe(limpo, desenha.dilata(letra, 1))
    livre = letra & ~desenha.dilata(np.isin(novo, [v for t in desenha_mapa.TRACOS for v in (t["borda"], t["cheio"])]), 0)
    limpo[livre] = pal[novo][livre]                      # terreno que o inglês deixou à mostra
    poe_fundo(g, limpo, letra, (0, 0), K)
    for (x, y, w, _, en), t in zip(nomes, desenha_mapa.TRACOS):
        n = desenha_mapa.CELULAS.get(k, {}).get(en, w)
        px, py = x * 16 + 16 * ((w - n) // 2) - 1216, y * 16 - 976
        if 0 <= px < velho.shape[1] and 0 <= py < velho.shape[0]:
            escreve(g, K, t["fonte"], t["size"], px + t["x"], py + t["y"], t["texto"], pal[t["cheio"]], 1, "la", t["aperta"], pal[t["borda"]])


def com_letras(jogo, nome, im, velho, novo, cor, linhas, prontas):
    """im: a arte ampliada do original. -> a mesma com o inglês no lugar do que o jogo trocou."""
    H, W = novo.shape
    K = max(2, round(im.width / W))
    g = np.asarray(im.resize((W * K, H * K), Image.LANCZOS) if im.size != (W * K, H * K) else im, np.float32).copy()
    longo = {"ed4": nome, "ed3": nome}.get(jogo) or "ED5_" + nome + ("_bmp" if nome == "DT07_sc03_bg2" else "_mmv_q000" if nome == "DT07_sc03_07" else "")
    if longo in [x[0] for x in desenha_logo.JOGOS[jogo][1]]:
        logotipo(jogo, longo, g, K, prontas)
        if longo == "DT13_0641":
            x0, y0, x1, y1 = caixa = 120, 224, 520, 238
            g[y0 * K:y1 * K, x0 * K:x1 * K] = desenha_logo.credito(cor(velho), caixa, desenha_logo.CREDITO, K)
    elif nome.endswith("_mapa"):
        nomes_do_capitulo(nome, g, K, velho, novo, cor(np.arange(256)))
    else:
        tsv = {"ed3": lambda: next(r["imagem"] for r in linhas if r["imagem"].startswith("ED3_DT15.DAT 0009")),
               "ed4": lambda: "LIB/SYSTEM.DAT 6", "ed5": lambda: f"ED5_DT09:{nome[-4:]}"}[jogo]()
        if nome == "DT09_0018" and not any(r["imagem"] == tsv for r in linhas):
            tsv = "ED5_DT09:0010"
        nomes_latinos(jogo, linhas, tsv, g, K)
    return Image.fromarray(np.uint8(np.clip(g, 0, 255) + .5))


# ---------------------------------------------------------------- o arquivo
def macia(im):
    """Sem a transparência: a cor da borda da pintura continua para fora, senão o recorte ganha um halo."""
    a = np.asarray(im, np.float32)
    rgb, alfa = a[..., :3], a[..., 3:] / 255
    sai, feito = rgb * alfa, alfa.copy()
    for raio in (1, 3, 9, 27):
        p = np.asarray(Image.fromarray(np.uint8(rgb * alfa + .5)).filter(ImageFilter.BoxBlur(raio)), np.float32)
        q = np.asarray(Image.fromarray(np.uint8(alfa[..., 0] * 255 + .5)).filter(ImageFilter.BoxBlur(raio)), np.float32)[..., None] / 255
        novo = (feito < .5) & (q > .02)
        sai = np.where(novo, p / np.maximum(q, .02), np.where(feito >= .5, sai, 0))
        feito = np.where(novo, 1, feito)
    opaco = alfa >= .5
    return Image.fromarray(np.uint8(np.clip(np.where(opaco, rgb, sai), 0, 255)))


def arquivo(im, **como):
    b = io.BytesIO()
    im.save(b, **como)
    return b.getvalue()


def centro(jogo, rel, im, tam):
    """Arte do Gemini que não é a imagem inteira (_gemini/fila.json): com laterais novas, só o meio é do jogo; só a parte pintada, o resto fica transparente."""
    if abs(im.width / im.height * tam[1] / tam[0] - 1) < .02:
        return im
    fila = json.loads((ARTE / "_gemini/fila.json").read_text("utf-8"))["saidas"]
    desta = next((s for s in fila if (s["jogo"], s["arquivo"]) == (JOGOS[jogo], rel)), {})
    onde, (x0, y0, x1, y1) = desta.get("onde"), desta.get("caixa", (0, 0, *tam))
    if not onde and abs(im.width / im.height * (y1 - y0) / (x1 - x0) - 1) < .02:
        k = im.width / (x1 - x0)
        inteira = Image.new("RGBA", (round(tam[0] * k), round(tam[1] * k)))
        inteira.paste(im.convert("RGB"), (round(x0 * k), round(y0 * k)))
        return inteira
    if not onde:
        sys.exit(f"{jogo} {rel}: {im.size} não tem a proporção do original {tam}. Tirar de ampliadas/ (vale a do JaNai) ou gerar de novo")
    x, y, w, h = (v * im.width / 1344 for v in onde)     # a fila mede numa tela de 1344x756
    return im.crop((round(x), round(y), round(x + w), round(y + h)))


def com_beira(im, antiga, tam, de, ate):
    """A beira da arte antiga, em volta da nova, com passagem gradual. de, ate: pontos do jogo."""
    w, h = antiga.size
    y, x = np.mgrid[:h, :w]
    longe = np.minimum.reduce([x, y, w - 1 - x, h - 1 - y]) * tam[0] / w
    m = Image.fromarray(np.uint8(np.clip((longe - de) / (ate - de), 0, 1) * 255))
    return Image.composite(im.convert("RGB").resize((w, h), Image.LANCZOS), antiga.convert("RGB"), m)


def monta(jogo, folhas):
    mod, base, teste = desenha.modulo(jogo), ARTE / JOGOS[jogo], ROOT / "work/teste" / jogo
    sai = ROOT / "work/arte" / jogo
    sai.mkdir(parents=True, exist_ok=True)
    onde = origens(jogo)
    with (ROOT / "traducao" / jogo / "imagens.tsv").open(encoding="utf-8") as f:
        linhas = list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))
    achadas = {}
    for pasta in ("ampliadas_janai", "ampliadas"):       # a do Gemini, que vem depois, vale mais
        for p in (base / pasta).rglob("*.png"):
            if pasta == "ampliadas" and p.stem in VALE_A_ANTIGA:
                print(f"{jogo} {p.stem}: vale a do JaNai, {VALE_A_ANTIGA[p.stem]}")
                continue
            achadas[p.relative_to(base / pasta).as_posix()] = p
    for rel in onde:
        if Path(rel).stem in MOLDURAS:
            achadas[rel] = ROOT / "work/molduras" / f"{MOLDURAS[Path(rel).stem]}.png"
    lista, prontas, ruins, itens, gemini = sorted(achadas), {}, [], [], 0
    lista.sort(key=lambda r: "titulo_logos" in r)        # um logotipo usa o fundo de outra pintura
    for rel in lista:
        nome = Path(rel).stem
        if nome in FORA:
            print(f"{jogo} {nome}: fora, {FORA[nome]}")
            continue
        velho = pontos(jogo, mod, mod.GAME, nome, onde[rel])
        novo = pontos(jogo, mod, teste, nome, onde[rel])
        orig = Image.open(base / "originais" / rel)
        assert orig.size == velho.shape[::-1] and velho.shape == novo.shape, rel
        alfa = np.asarray(orig.convert("RGBA"))[..., 3]
        o = np.asarray(orig.convert("RGB"))
        trocado = nome.startswith("DT09")                # do V: nessas a arte foi exportada com o vermelho no lugar do azul
        if trocado:
            o = o[..., ::-1]
        furo, cores = -1, np.zeros((256, 3), np.uint8)
        if jogo == "ed4":
            assert np.abs(rgb555(velho).astype(int) - o).max() <= 1, rel
            cor = rgb555
        else:
            for i in np.unique(velho[alfa > 0]):
                v = np.unique(o[(velho == i) & (alfa > 0)], axis=0)
                assert len(v) == 1, (rel, i, v)
                cores[i] = v[0]
            if (alfa == 0).any():
                furo = int(np.bincount(velho[alfa == 0]).argmax())
                assert (velho[alfa == 0] == furo).all(), rel
            cor = lambda v, c=cores: c[v]
        lados = nome in MOLDURAS and orig.size == (640, 480)
        if nome == "DT15_0001":
            novo = velho = velho.copy()
            for x0, y0, x1, y1 in PAINEIS:
                novo[y0:y1, x0:x1] = furo
            difere = velho != pontos(jogo, mod, ROOT / "work/teste" / jogo, "DT15_0000", "")
            difere[:360] = False
            novo[difere & (velho == np.bincount(velho[difere]).argmax())] = furo       # HP, Lv e VP: aqui são da pintura; em pixel, como o jogo os escreve no mapa
        im = Image.open(achadas[rel]) if lados else centro(jogo, rel, Image.open(achadas[rel]), orig.size)
        if nome in BEIRA and "ampliadas_janai" not in achadas[rel].parts:
            im = com_beira(im, Image.open(base / "ampliadas_janai" / rel), orig.size, *BEIRA[nome])
        im = macia(im) if furo >= 0 and im.mode == "RGBA" else im.convert("RGB")
        if trocado:
            im = Image.fromarray(np.asarray(im)[..., ::-1])
        gemini += "ampliadas_janai" not in achadas[rel].parts
        if (velho != novo).any() and not lados:
            im = com_letras(jogo, nome, im, velho, novo, cor, linhas, prontas)
            if folhas:
                im.save(sai / f"{nome}.png")
        prontas[nome] = np.asarray(im)
        meio = (im.width - im.height * orig.width / orig.height) / 2 if lados else 0
        volta = np.asarray(im.resize(orig.size, Image.BOX, (meio, 0, im.width - meio, im.height)), int)       # do tamanho do jogo, é a mesma imagem?
        if (velho != novo).any() and jogo != "ed4":      # o logotipo refeito pode vir de outra paleta: valem as cores da cópia grande
            for i in np.unique(novo):
                if "titulo_logos" in rel or i not in velho:
                    cores[i] = np.median(volta[novo == i], 0)
        d = np.abs(volta - cor(novo)).mean(-1)
        d[novo == furo] = 0
        blocos = np.asarray(Image.fromarray(d.astype(np.float32)).resize((max(1, orig.width // 16), max(1, orig.height // 16)), Image.BOX))
        if d.mean() > 12 or blocos.max() > 60:
            ruins.append(f"{nome}: longe da imagem do jogo, média {d.mean():.1f}, pior pedaço {blocos.max():.0f}")
        print(f"{jogo} {nome}: {im.width / orig.width:.2f}x, diferença {d.mean():.1f}, pior pedaço {blocos.max():.0f}{', com letra' if (velho != novo).any() else ''}", flush=True)
        if jogo == "ed4":                                # o que o jogo põe na tela: 5, 6 e 5 bits
            novo = ((novo & 0x7FE0) << 1 | novo & 31).astype(np.uint16)
        elif nome in SOMA:
            assert novo.max() + SOMA[nome] < 256 and furo < 0, nome
            novo, cores = novo + np.uint8(SOMA[nome]), np.roll(cores, SOMA[nome], 0)
        pal = np.zeros(256, "<u4")
        pal[:] = 0xFF000000 | cores[:, 0].astype(np.uint32) << 16 | cores[:, 1].astype(np.uint32) << 8 | cores[:, 2]
        itens.append((nome, novo, furo, lados, pal.tobytes(), arquivo(Image.fromarray(novo), format="PNG", optimize=True),
                      arquivo(im, format="JPEG", quality=95, subsampling=0, optimize=True)))
    if ruins:                                            # o arquivo de antes fica: nada torto chega ao jogo nem ao instalador
        return [f"{jogo} {r}" for r in ruins]
    at, tabela, corpo = 16 + len(itens) * (ENTRADA.size + 1024), b"", b""
    for nome, novo, furo, lados, pal, a, b in itens:
        tabela += ENTRADA.pack(novo.shape[1], novo.shape[0], novo.dtype.itemsize, furo, MINIMO.get(nome, 2500), lados, at + len(corpo), len(a), at + len(corpo) + len(a), len(b)) + pal
        corpo += a + b
    (sai / "GAGART.DAT").write_bytes(struct.pack("<8s2I", b"GAGART1", len(itens), ENTRADA.size + 1024) + tabela + corpo)
    (sai / "lista.txt").write_text("\n".join(f"{i}\t{x[0]}" for i, x in enumerate(itens)), "utf-8")
    shutil.copyfile(sai / "GAGART.DAT", teste / "GAGART.DAT")
    print(f"{jogo}: {len(itens)} artes, {gemini} do Gemini, {(sai / 'GAGART.DAT').stat().st_size / 1e6:.1f} MB")
    return []


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    ruins = [r for j in [a for a in sys.argv[1:] if a in JOGOS] or JOGOS for r in monta(j, "--folhas" in sys.argv)]
    if ruins:
        sys.exit("\n".join([f"{len(ruins)} avisos, e o arquivo desses jogos não mudou:", *ruins]))
