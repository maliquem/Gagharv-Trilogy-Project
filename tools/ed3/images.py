"""Imagens do ED3: exporta em PNG as que têm texto e as grava de volta (tools/imagens.py). Formato em docs/formatos/ed3.md.
Uso: python -X utf8 -I tools/ed3/images.py [PASTA] [--quadros]     --quadros: também os quadros da abertura
"""
import io
import csv
import struct
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ed3fmt as F  # noqa: E402
import imagens  # noqa: E402

DST = F.ROOT / "work" / "img" / "ed3"
# (pacote, entrada, paleta no mesmo pacote): a paleta foi escolhida olhando o resultado, não lida do código
PICS = [
    (13, 212, 5), (13, 224, 5), (13, 236, 5), (13, 248, 5), (13, 260, 5), (13, 290, 8), (13, 310, 7), (13, 355, 7), (13, 487, 10), (13, 564, 12), (13, 641, 14), (13, 1093, 37), (13, 1094, 38),
    (14, 27, 0), (14, 40, 0), (14, 52, 0), (14, 81, 0), (14, 118, 2), (14, 132, 2), (14, 146, 2), (14, 160, 2), (14, 174, 2),
    (14, 317, 2), (14, 575, 12), (14, 593, 12), (14, 637, 12), (14, 649, 12),
]
CHAPTERS = [(0, 93, 99, 100), (1, 105, 108, 109), (2, 105, 106, 107), (3, 100, 101, 102), (4, 119, 120, 121),
            (5, 113, 114, 115), (6, 102, 103, 104)]   # mapa, peças, combinações


@lru_cache(None)
def pack(k):
    return F.lbdat.read(F.pack_path(F.GAME, k))


@lru_cache(None)
def entry(k, n):
    return F.lbdat.unpack(pack(k)[n])[0]


def palette(d):
    """1024 bytes, R G B e um byte de marca por cor."""
    return np.frombuffer(d[:1024], np.uint8).reshape(256, 4)[:, :3]


def picture(d, pal, at=0):
    """u32 largura, u32 altura e um byte por ponto."""
    w, h = struct.unpack_from("<2I", d, at)
    return Image.fromarray(pal[np.frombuffer(d, np.uint8, w * h, at + 8).reshape(h, w)])


def compose(mp, tiles, combos):
    """Mapa de 128 colunas: u16 >> 6 = peça (< 256) ou combinação de até 12 peças empilhadas."""
    cells = np.frombuffer(mp, "<u2").reshape(-1, 128) >> 6
    t = np.frombuffer(tiles[:65536], np.uint8).reshape(256, 16, 16)
    m = np.frombuffer(combos, np.uint8).reshape(-1, 16)
    out = np.zeros((cells.shape[0] * 16, 2048), np.uint8)
    for y, x in np.ndindex(cells.shape):
        v = int(cells[y, x])
        for n in [v] if v < 256 else m[(v - 256) % len(m)][:12]:
            if n:
                o = out[y * 16:y * 16 + 16, x * 16:x * 16 + 16]
                o[t[n] > 0] = t[n][t[n] > 0]
    return out


GAME = F.GAME
# quadros que aparecem e somem (abertura no DT13, narração do final no DT14): (pacote, primeiro, último, paleta). Exporta só com --quadros
QUADROS = [(13, 202, 274, 5), (13, 275, 275, 7), (13, 276, 299, 8), (13, 300, 324, 7), (13, 325, 355, 7), (13, 1057, 1092, 37), (14, 15, 64, 0), (14, 65, 101, 0), (14, 106, 175, 2), (14, 558, 593, 12)]
NAMES = {f"DT{k:02}_{n:04}": (f"ED3_DT{k:02}.DAT", ("pic", n, p, k)) for k, n, p in PICS}
LISTA = NAMES | {f"DT{k:02}_{a:04}_mapa": (f"ED3_DT{k:02}.DAT", ("mapa", a, b, c)) for k, a, b, c in CHAPTERS}
LISTA |= {"DT15_0009": ("ED3_DT15.DAT", ("cru", 9, 10)), "falcom": ("falcom.bmp", ("bmp", None))}
LISTA |= {"DT02_0061": ("ED3_DT02.DAT", ("pecas", 61))}          # peças 16x16 do vinte-e-um: a 1 é o 枚
LISTA |= {f"DT21_{n:04}": ("ED3_DT21.DAT", ("bmp", n)) for n in range(3)}
EXTRAS = {f"DT{k:02}_{n:04}": (f"ED3_DT{k:02}.DAT", ("pic", n, p, k)) for k, a, z, p in QUADROS for n in range(a, z + 1) if f"DT{k:02}_{n:04}" not in NAMES}
# nomes dos mapas de capítulo: uma faixa de 16 pontos por nome, na ordem do TSV. A cor 31 (magenta) deixa ver o terreno.
EXTRAS |= {f"DT{k:02}_{a:04}_nomes": (f"ED3_DT{k:02}.DAT", ("nomes", k)) for k, a, b, c in CHAPTERS}
# shortcut: cinza, a paleta das peças dos mapas não foi achada; trocar quando for
GRAY = np.repeat((np.maximum(np.arange(256) - 32, 0) * 5 % 256)[:, None], 3, 1).astype(np.uint8)


def render(mp, tiles, combos):
    """Como o jogo mostra: mapa inteiro, com a cor 31 transparente."""
    cells = np.frombuffer(mp, "<u2").reshape(-1, 128) >> 6
    t = np.frombuffer(tiles[:65536], np.uint8).reshape(256, 16, 16)
    m = np.frombuffer(combos, np.uint8).reshape(-1, 16)
    out = np.zeros((cells.shape[0] * 16, 2048), np.uint8)
    for y, x in np.ndindex(cells.shape):
        for n in pilha(cells, m, y, x):
            o = out[y * 16:y * 16 + 16, x * 16:x * 16 + 16]
            o[(t[n] > 0) & (t[n] != 31)] = t[n][(t[n] > 0) & (t[n] != 31)]
    return out


def pilha(cells, combos, y, x):
    """Peças de uma célula do mapa, de baixo para cima."""
    v = int(cells[y, x])
    return [int(n) for n in ([v] if v < 256 else combos[(v - 256) % len(combos)][:12]) if n]


def fontes(mp, tiles, combos):
    """Como compose, mas no recorte exportado e dando o byte das peças que aparece em cada ponto (-1 = nenhum)."""
    cells = np.frombuffer(mp, "<u2").reshape(-1, 128) >> 6
    t = np.frombuffer(tiles[:65536], np.uint8).reshape(256, 16, 16)
    at = np.arange(65536).reshape(256, 16, 16)
    m = np.frombuffer(combos, np.uint8).reshape(-1, 16)
    out = np.full((cells.shape[0] * 16, 2048), -1)
    for y, x in np.ndindex(cells.shape):
        v = int(cells[y, x])
        for n in [v] if v < 256 else m[(v - 256) % len(m)][:12]:
            if n:
                out[y * 16:y * 16 + 16, x * 16:x * 16 + 16][t[n] > 0] = at[n][t[n] > 0]
    return out[640:1280, 1024:2048]


def abre(data, key):
    """-> (bytes onde ficam os pontos, posição de cada ponto, paleta, função que devolve o arquivo com os bytes novos)."""
    kind = key[0]
    if kind == "bmp":
        n = key[1]
        b = data if n is None else imagens.entradas(data)[n]   # DT21: bitmap sem compressão
        return (bytearray(b), *imagens.bmp(b), lambda x: x if n is None else imagens.troca(data, n, x))
    es = imagens.entradas(data)
    one = lambda n: F.lbdat.unpack(es[n])[0]
    n = key[2] if kind == "mapa" else key[1]
    d, end = F.lbdat.unpack(es[n])

    def close(x):
        return imagens.troca(data, n, F.lbdat.squeeze(x) + es[n][end:])
    if kind == "mapa":
        return bytearray(d), fontes(one(key[1]), d, one(key[3])), GRAY, close
    if kind == "pecas":
        return bytearray(d), np.arange(len(d)).reshape(-1, 16), GRAY, close
    if kind == "cru":
        return bytearray(d), np.arange(768 * 512).reshape(512, 768), palette(one(key[2])), close
    w, h = struct.unpack_from("<2I", d)
    pal = palette(entry(key[3], key[2]))
    return bytearray(d), 8 + np.arange(w * h).reshape(h, w), pal, close


def paleta_nomes():
    pal = GRAY.copy()
    pal[31] = (255, 0, 255)
    return pal


@lru_cache(None)
def caixas(k):
    """[(coluna, linha, células, japonês, inglês)] dos nomes do mapa do capítulo k, nas células do mapa inteiro."""
    a = next(c[1] for c in CHAPTERS if c[0] == k)
    with (F.ROOT / "traducao" / "ed3" / "imagens.tsv").open(encoding="utf-8") as f:
        linhas = [r for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE)
                  if r["tipo"] == "mapa" and r["imagem"].startswith(f"ED3_DT{k:02}.DAT {a:04}") and r["japonês"] != r["inglês"]]
    out = []
    for r in linhas:
        x, y, w = int(r["x"]) + 1024, int(r["y"]) + 640, int(r["largura"])
        assert x % 16 == y % 16 == w % 16 == 0, r
        out.append((x // 16, y // 16, w // 16, r["japonês"], r["inglês"]))
    return out


def capitulo(data, k):
    """-> (entradas, {a,b,c: bytes abertos}, células, combinações, peças)."""
    a, b, c = next(t for t in CHAPTERS if t[0] == k)[1:]
    es = imagens.entradas(data)
    d = {n: F.lbdat.unpack(es[n])[0] for n in (a, b, c)}
    return ((a, b, c), es, d, np.frombuffer(d[a], "<u2").reshape(-1, 128).copy(),
            np.frombuffer(d[c], np.uint8).reshape(-1, 16).copy(), np.frombuffer(d[b][:65536], np.uint8).reshape(256, 16, 16).copy())


def faixas_nomes(data, k):
    _, _, _, mapa, cm, t = capitulo(data, k)
    cells, nomes = mapa >> 6, caixas(k)
    out = np.full((16 * len(nomes), 16 * max(n[2] for n in nomes)), 31, np.uint8)
    for i, (x, y, w, _, _) in enumerate(nomes):
        for j in range(w):
            topo = t[pilha(cells, cm, y, x + j)[-1]]
            if (topo == 31).any():                       # sem a cor 31 é o próprio terreno: não há letra na célula
                out[16 * i:16 * i + 16, 16 * j:16 * j + 16] = topo
    return out


def poe_nomes(data, k, new, tudo):
    """Grava as faixas dos nomes: cada célula ganha peça e combinação próprias (o japonês reparte as peças entre nomes,
    como letras de uma fonte), e as cópias da célula fora do nome (rolo do pergaminho) vão junto."""
    (a, b, c), es, d, mapa, cm, t = capitulo(data, k)
    pal = paleta_nomes().astype(int)
    old = faixas_nomes(data, k)
    if (pal[old] == new).all() and not tudo:
        return data
    idx = np.where((pal[old] == new).all(-1), old, ((new[..., None, :].astype(int) - pal) ** 2).sum(-1).argmin(-1)).astype(np.uint8)
    if (idx == old).all() and not tudo:
        return data
    cells = mapa >> 6
    alvo = {}                                            # (linha, coluna) -> (terreno, peça velha, desenho novo)
    for i, (x, y, w, _, _) in enumerate(caixas(k)):
        for j in range(w):
            s = pilha(cells, cm, y, x + j)
            letra = (t[s[-1]] == 31).any()
            alvo[y, x + j] = (tuple(s[:-1] if letra else s), s[-1] if letra else 0, idx[16 * i:16 * i + 16, 16 * j:16 * j + 16])
    # o mapa inteiro: fora da janela ficam as cópias que a cena amplia e rola
    todas = list(np.ndindex(cells.shape))
    pilhas = {q: pilha(cells, cm, *q) for q in todas}
    glifos = {v[1] for v in alvo.values() if v[1]}
    copias = [q for q in todas if q not in alvo and pilhas[q] and pilhas[q][-1] in glifos]
    outras = {n for q in set(todas) - set(alvo) - set(copias) for n in pilhas[q]}
    outras |= {n for v in alvo.values() for n in v[0]}
    # as peças de letra são do nome: recebem o desenho novo; só completa a reserva peça vazia e sem uso. Peça desenhada
    # que o mapa não cita não é livre: os bonecos da cena (nuvens, pontos das cidades) usam as peças pelo número
    reserva = sorted(glifos - outras) + [n for n in range(1, 256) if n not in glifos and not any(n in v for v in pilhas.values())
                                         and np.isin(t[n], (0, 31)).all()]
    usados = set(cells.ravel().tolist())
    livres = iter(256 + i for i in range(len(cm)) if not cm[i].any() and 256 + i not in usados)
    pecas, combos, novo, peca_de = {}, {}, {}, {}

    def poe_celula(p, s):
        assert len(s) <= 12
        if s not in combos:
            combos[s] = next(livres)
            cm[combos[s] - 256] = 0
            cm[combos[s] - 256, :len(s)] = s
        novo[p] = combos[s]
    for p, (terreno, velha, desenho) in alvo.items():
        chave = desenho.tobytes()                        # célula sem letra também leva peça (vazia): ver() lê sempre a de cima
        if chave not in pecas:
            assert reserva, (k, "faltam peças livres")
            pecas[chave] = reserva.pop(0)
            t[pecas[chave]] = desenho
        peca_de[p] = (pecas[chave],)
        poe_celula(p, terreno + peca_de[p])

    def parecido(p, q):
        dy, dx = p[0] - q[0], p[1] - q[1]
        return sum(pilhas[q[0] + i, q[1] + j][:-1] == pilhas[q[0] + i + dy, q[1] + j + dx][:-1] for i in (-1, 0, 1) for j in range(-4, 5)
                   if (q[0] + i + dy, q[1] + j + dx) in pilhas and (q[0] + i, q[1] + j) in pilhas)
    for p in copias:
        q = max((q for q, v in alvo.items() if v[1] == pilhas[p][-1]), key=lambda q: parecido(p, q))
        poe_celula(p, tuple(pilhas[p][:-1]) + peca_de[q])
    for p, v in novo.items():
        mapa[p] = v << 6 | mapa[p] & 63
    feito = {a: mapa.tobytes(), b: t.tobytes() + d[b][65536:], c: cm.tobytes()}
    for n, x in feito.items():
        e = F.lbdat.unpack(es[n])[1]
        data = imagens.troca(data, n, F.lbdat.squeeze(x) + es[n][e:])
    return data


def ver(data, key):
    if key[0] == "nomes":
        return paleta_nomes()[faixas_nomes(data, key[1])]
    return imagens.cores(*abre(data, key)[:3])


def poe(data, key, new, tudo):
    if key[0] == "nomes":
        return poe_nomes(data, key[1], new, tudo)
    buf, src, pal, close = abre(data, key)
    old = bytes(buf)
    name = next(n for n, (_, k) in (LISTA | EXTRAS).items() if k == key)
    imagens.pinta(buf, src, pal, new, name)
    return close(bytes(buf)) if tudo or bytes(buf) != old else data


def area(data, key, m):
    """Marca de prova num mapa: num trecho desenhado, e em todo lugar onde as mesmas peças aparecem."""
    if key[0] != "mapa":
        return m
    src = abre(data, key)[1]
    y, x = np.argwhere(src[320:] >= 0)[0] + (320, 0)
    part = src[y:y + 8, x:x + 8]
    return np.isin(src, part[part >= 0])


def letreiro(texto, largura, miudo=False):
    """Faixa de fim de capítulo -> matriz largura x 48 (os 32 pontos de baixo são a faixa; os 16 de cima, folga):
    letra na cor 25, relevo na 26, 31 transparente. O pergaminho vai do ponto 10 ao 41; abaixo é a borda rasgada."""
    def fonte(c):
        return ImageFont.truetype(imagens.fonte(r"C:\Windows\Fonts\palab.ttf"), c)
    cabe = largura - 6
    linhas, centros = [texto], (32,)
    corpo = next((c for c in (19, 18, 17, 16, 15, 14, 13, 12)[4 * miudo:] if fonte(c).getlength(texto) <= cabe), None)
    if corpo and corpo <= 15:
        centros = (24,)   # a letra miúda cabe numa só fileira de peças (16 a 31): gasta metade das peças e sobe da borda rasgada
    if not corpo:   # nem na letra menor: duas linhas, a quebra que deixa as duas mais curtas, subindo para a folga
        p = texto.split(" ")
        linhas, centros = min(([" ".join(p[:i]), " ".join(p[i:])] for i in range(1, len(p))), key=lambda l: max(map(fonte(13).getlength, l))), (16, 32)
        corpo = next(c for c in (13, 12) if max(map(fonte(c).getlength, linhas)) <= cabe)
    im = Image.new("L", (largura, 48))
    d = ImageDraw.Draw(im)
    d.fontmode = "1"   # sem suavização: com corte o "m" miúdo vira "rn"
    for t, y in zip(linhas, centros):
        d.text((largura / 2, y), t, font=fonte(corpo), fill=255, anchor="mm")
    m = np.array(im) > 0
    relevo = np.zeros_like(m)
    relevo[1:] |= m[:-1]
    if corpo > 13:   # na letra miúda o relevo dos dois lados fecha os vãos
        relevo[:, 1:] |= m[:, :-1]
    return np.where(m, 25, np.where(relevo, 26, 31)).astype(np.uint8)


def faixas(out):
    """"Título -- The End" e "Next, ..." das passagens de capítulo (linhas `faixa` do imagens.tsv), gravados em out.

    A faixa são bonecos de 64 de largura do mapa: a tabela de quadros dá, para cada coluna de 16, até 4 peças, de baixo para cima."""
    with (F.ROOT / "traducao" / "ed3" / "imagens.tsv").open(encoding="utf-8") as f:
        linhas = [r for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE) if r["tipo"] == "faixa"]
    for arq, mapa in sorted({tuple(r["imagem"].split()) for r in linhas}):
        textos = {r["bloco"]: r["inglês"].replace("--", "\u2014") for r in linhas if r["imagem"] == f"{arq} {mapa}"}
        path = Path(out) / arq
        data = (path if path.exists() else F.GAME / arq).read_bytes()
        es = imagens.entradas(data)
        um = lambda n: F.lbdat.unpack(es[n])[0]
        b = bytes(um(int(mapa)))
        listas = []
        for p in F.roots(b, "mapa")[2][:2]:   # folhas de peças e tabelas de quadros: (vaga, tamanho, DT << 12 | entrada)
            o, lista = F.u16(b, p), []
            while b[o] != 0xFF:
                lista.append((b[o], b[o + 1], F.u16(b, o + 2)))
                o += 4
            listas.append(lista)
        t, n = F.u16(b, 14), F.u16(b, 16)
        bonecos = [r for r in (b[t + 16 * j:t + 16 * j + 16] for j in range(n - 1)) if r[1] == 0x3A]   # y da faixa
        folha, vagas = next((e & 0xFFF, n) for vaga, n, e in listas[0] if vaga == bonecos[0][5])
        quadros = {8 * vaga + j: (e & 0xFFF, 16 * j) for vaga, _, e in listas[1] if 0 < e < 0xC000 for j in range(len(um(e & 0xFFF)) // 16)}
        pecas = np.frombuffer(um(folha), np.uint8).reshape(-1, 256).copy()
        tabelas = {e: bytearray(um(e)) for e, _ in quadros.values()}
        faixa = [[r[4] for r in sorted(bonecos, key=lambda r: r[0]) if (r[0] - 0x49) % 4 == resto] for resto in (0, 2)]
        da_faixa = {quadros[q] for linha in faixa for q in linha}
        usadas = lambda lugares: {v - 1 for e, o in lugares for v in um(e)[o:o + 16] if v}
        vazias = {i for i, p in enumerate(pecas) if np.isin(p, (0, 31)).all()} - usadas(set(quadros.values()))
        # a folha só tem na memória as `vagas` de 16 peças que o mapa pede; além disso está a folha seguinte
        livres, feitas = sorted(i for i in usadas(da_faixa) | vazias if i < 16 * vagas), {}
        celulas = lambda img: {img[y:y + 16, x:x + 16].tobytes() for x in range(0, img.shape[1], 16) for y in (0, 16, 32)
                               if (img[y:y + 16, x:x + 16] != 31).any()}
        imgs = [letreiro(textos[b], 64 * len(l)) for b, l in zip("12", faixa)]
        while len(set().union(*map(celulas, imgs))) > len(livres):   # peças de menos: a maior frase vai para a letra miúda
            normais = [i for i, x in enumerate(imgs) if (x != letreiro(textos["12"[i]], x.shape[1], True)).any()]
            if not normais:
                raise ValueError(f"faixa {arq} {mapa}: faltam peças")
            i = max(normais, key=lambda i: len(celulas(imgs[i])))
            imgs[i] = letreiro(textos["12"[i]], imgs[i].shape[1], True)
        for img, linha in zip(imgs, faixa):
            for i, q in enumerate(linha):
                e, o = quadros[q]
                reg = bytearray(16)
                for c in range(4):
                    for z, y in enumerate((32, 16, 0)):   # de baixo para cima
                        peca = img[y:y + 16, 64 * i + 16 * c:64 * i + 16 * c + 16].tobytes()
                        if set(peca) != {31}:
                            if peca not in feitas:
                                feitas[peca] = livres.pop(0)
                                pecas[feitas[peca]] = np.frombuffer(peca, np.uint8)
                            reg[4 * c + z] = feitas[peca] + 1
                tabelas[e][o:o + 16] = reg
        for e, novo in [(folha, pecas.tobytes()), *((e, bytes(x)) for e, x in tabelas.items())]:
            if novo != um(e):
                fim = F.lbdat.unpack(es[e])[1]
                data = imagens.troca(data, e, F.lbdat.squeeze(novo) + es[e][fim:])
        path.write_bytes(data)


if __name__ == "__main__":
    quadros = "--quadros" in sys.argv
    args = [a for a in sys.argv[1:] if a != "--quadros"]
    dst = Path(args[0]) if args else DST
    dst.mkdir(parents=True, exist_ok=True)
    for k, n, p in PICS:
        picture(entry(k, n), palette(entry(k, p))).save(dst / f"DT{k:02}_{n:04}.png")
    for name, (_, (_, n, p, k)) in [x for x in EXTRAS.items() if x[1][1][0] == "pic"] if quadros else ():
        picture(entry(k, n), palette(entry(k, p))).save(dst / f"{name}.png")
    for k, a, b, c in CHAPTERS:
        Image.fromarray(GRAY[compose(entry(k, a), entry(k, b), entry(k, c))]).crop((1024, 640, 2048, 1280)).save(dst / f"DT{k:02}_{a:04}_mapa.png")
    Image.fromarray(palette(entry(15, 10))[np.frombuffer(entry(15, 9), np.uint8).reshape(512, 768)]).save(dst / "DT15_0009.png")
    for n in range(3):
        Image.open(io.BytesIO(pack(21)[n])).save(dst / f"DT21_{n:04}.png")
    Image.open(F.GAME / "falcom.bmp").save(dst / "falcom.png")
    Image.fromarray(ver((F.GAME / "ED3_DT02.DAT").read_bytes(), ("pecas", 61))).save(dst / "DT02_0061.png")
    print(len(list(dst.glob("*.png"))), "imagens em", dst)
