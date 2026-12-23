"""Imagens do ED5 em PNG, e a volta (tools/imagens.py): python -X utf8 -I tools/ed5/images.py [PASTA]     (padrão: work/tmp/ed5/img, tudo)
Só as que têm texto japonês, listadas em docs/formatos/ed5_imagens.tsv, vão para work/img/ed5: --texto     --quadros: cada quadro dos `.mmv` delas
Formatos: bitmap do Windows; paleta de 256 cores + (u32 largura, u32 altura, 8 bits por ponto); células de 16 x 16; `.mmv` (animação).
"""
import csv
import io
import struct
import sys
from functools import lru_cache
from itertools import groupby
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from game import GAME, ROOT, lbdat  # noqa: E402
import imagens  # noqa: E402
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageStat  # noqa: E402

TSV = ROOT / "docs" / "formatos" / "ed5_imagens.tsv"


def index(b):
    """ED5_DT07, 08 e 10: índice de 28 bytes por item (nome 20, u32 tamanho, u32 posição)."""
    for p in range(0, struct.unpack_from("<I", b, 24)[0], 28):
        size, pos = struct.unpack_from("<2I", b, p + 20)
        yield b[p:p + 20].split(b"\0")[0].decode(), b[pos:pos + size]


def colors(b):
    """Paleta azul, verde, vermelho, 0."""
    return b"".join(bytes((b[i + 2], b[i + 1], b[i])) for i in range(0, 1024, 4))


def picture(w, h, px, pal):
    im = Image.frombytes("P", (w, h), bytes(px))
    im.putpalette(colors(pal))
    return im


def frame(px, c):
    """Um quadro por cima do anterior em px. Decodificador do exe: 0x472580."""
    n, i, o, end = len(c), 0, 0, len(px)
    while i < n and o < end:
        k = c[i]
        if k == 0xFC:  # pula: fica o quadro anterior
            o += c[i + 1]
            i += 2
        elif k == 0xFD:
            px[o:o + c[i + 1]] = c[i + 2:i + 3] * c[i + 1]
            o += c[i + 1]
            i += 3
        elif k >= 0xFE:  # copia de trás (FE) ou da frente (FF)
            d, m = c[i + 1] | (c[i + 2] & 0xF0) << 4, c[i + 3] | (c[i + 2] & 0x0F) << 8
            s = o - d if k == 0xFE else o + d
            for j in range(m):
                px[o + j] = px[s + j]
            o += m
            i += 4
        else:
            px[o] = k
            o += 1
            i += 1
    del px[end:]


def chunks(b):
    """-> [(posição, dados de um quadro)]"""
    p = 0x406
    while p + 4 <= len(b):
        n = struct.unpack_from("<I", b, p)[0]
        yield p, b[p + 4:p + 4 + n]
        p += 4 + n


def mmv(b):
    """`MV`, u16 largura, u16 altura, paleta 1024, quadros `u32 tamanho, dados`. -> imagens"""
    w, h = struct.unpack_from("<2H", b, 2)
    px = bytearray(w * h)
    for _, c in chunks(b):
        frame(px, c)
        yield picture(w, h, px, b[6:0x406])


def pick(frames):
    """O quadro mais nítido de cada metade (o texto entra e sai borrado, e um `.mmv` pode ter dois textos)."""
    def edges(i):
        return ImageStat.Stat(frames[i].convert("L").filter(ImageFilter.FIND_EDGES)).mean[0]
    half = len(frames) // 2
    return max(range(half or len(frames)), key=edges), max(range(half, len(frames)), key=edges)


def stack(a, b):
    out = Image.new("RGB", (a.width, a.height * 2 + 4), (255, 0, 255))
    out.paste(a.convert("RGB"), (0, 0))
    out.paste(b.convert("RGB"), (0, a.height + 4))
    return out


def sharpest(frames):
    """Os dois quadros escolhidos, empilhados."""
    return stack(*(frames[i] for i in pick(frames)))


def tiles(d, pal, cols=16):
    """Células de 16 x 16 pontos, 256 bytes cada, em ordem."""
    n = len(d) // 256
    out = Image.new("P", (cols * 16, (n + cols - 1) // cols * 16))
    out.putpalette(pal)
    for i in range(n):
        out.paste(Image.frombytes("P", (16, 16), d[i * 256:i * 256 + 256]), (i % cols * 16, i // cols * 16))
    return out


def all_images(want=None):
    """(arquivo, item, imagem). `want`: só estes pares; em ED5_DT01 o item `0010:28a` é o recorte de 2 x 2 células na célula 28a."""
    def ok(pack, item):
        return want is None or (pack, item) in want
    for pack in ("ED5_DT07", "ED5_DT08", "ED5_DT10"):
        for name, b in index((GAME / f"{pack}.DAT").read_bytes()):
            if ok(pack, name) and b[:2] == b"BM":
                yield pack, name, Image.open(io.BytesIO(b))
            elif ok(pack, name) and b[:2] == b"MV":
                yield pack, name, sharpest(list(mmv(b)))
    menu = lbdat.read(GAME / "ED5_DT09.DAT")
    for i, e in enumerate(menu):
        d, n = lbdat.unpack(e) if e else (b"", 0)
        if ok("ED5_DT09", f"{i:04}") and len(d) == 1024 and n < len(e):
            px = lbdat.unpack(e[n:])[0]
            yield "ED5_DT09", f"{i:04}", picture(*struct.unpack_from("<2I", px), px[8:], d)
    pal = colors(lbdat.unpack(menu[16])[0])  # as cores 96 a 255 são fixas no jogo; 16 a 95 trocam com o mapa
    if ok("ED5_DT09", "0002"):
        yield "ED5_DT09", "0002", tiles(lbdat.unpack(menu[2])[0], pal)
    for i, e in enumerate(lbdat.read(GAME / "ED5_DT02.DAT")):
        if e and ok("ED5_DT02", f"{i:04}"):
            d = lbdat.unpack(e)[0]
            if len(d) >= 2048 and struct.unpack_from("<H", d)[0] != 0x7FF:  # 7FF = tabela de montagem, não imagem
                # cor emprestada do mapa não está no pacote: sai em tons vivos, só para ler
                own = pal if max(d) > 95 else bytes(v for k in range(256) for v in ((k * 37) % 256, (k * 91) % 256, (k * 151) % 256))
                yield "ED5_DT02", f"{i:04}", tiles(d, own)
    for i, e in enumerate(lbdat.read(GAME / "ED5_DT01.DAT")):
        cut = [t for p, t in want if p == "ED5_DT01" and t.startswith(f"{i:04}:")] if want else []
        if len(e) < 0x200 or max(e[3:0x140:4]) > 1 or want and not cut:
            continue
        im = tiles(lbdat.unpack(e[0x140:])[0], (bytes(48) + b"".join(e[k:k + 3] for k in range(0, 0x140, 4))).ljust(768, b"\0"))
        if not want:
            yield "ED5_DT01", f"{i:04}", im
        for t in cut:
            y, x = divmod(int(t[5:], 16), 16)
            yield "ED5_DT01", t, im.crop((x * 16, y * 16, x * 16 + 32, y * 16 + 32))


# ---- a volta. Chave: (tipo, item[, célula ou quadro])

def encode(prev, cur):
    """Quadro cur por cima de prev: pula (FC), repete (FD) e pontos soltos."""
    out, n = bytearray(), len(cur)
    a = np.frombuffer(cur, np.uint8)
    same = a == np.frombuffer(prev, np.uint8)

    def ends(x):
        """Para cada ponto, onde acaba a corrida de valores iguais em x que começa nele."""
        cut = np.append(np.flatnonzero(x[1:] != x[:-1]) + 1, n)
        return np.repeat(cut, np.diff(cut, prepend=0)).tolist()
    stay, rep, same, o = ends(same), ends(a), same.tolist(), 0
    while o < n:
        s, r = min(stay[o] - o, 255) if same[o] else 0, min(rep[o] - o, 255)
        if s >= 3 and s >= r:
            out += bytes((0xFC, s))
            o += s
        elif r >= 4 or cur[o] >= 0xFC:
            out += bytes((0xFD, r, cur[o]))
            o += r
        else:
            out.append(cur[o])
            o += 1
    return bytes(out)


def movie(b):
    """-> [pontos de cada quadro]"""
    w, h = struct.unpack_from("<2H", b, 2)
    px = bytearray(w * h)
    for _, c in chunks(b):
        frame(px, c)
        yield bytes(px)


def rebuild(b, frames, redo=False):
    """`.mmv` com os quadros dados. O quadro que continua dando o mesmo resultado fica com os bytes de antes (redo: nenhum)."""
    out, end = bytearray(b[:0x406]), 0x406
    px = bytearray(len(frames[0]))
    for (p, c), want in zip(chunks(b), frames):
        got = bytearray(px)
        frame(got, c)
        if redo or got != want:
            c = encode(px, want)
        out += struct.pack("<I", len(c)) + c
        px = bytearray(want)
        end = p + 4 + struct.unpack_from("<I", b, p)[0]
    return bytes(out + b[end:])


def swap(data, name, b):
    """Pacote de índice (DT07, 08, 10) com o item trocado; os de depois andam."""
    first = struct.unpack_from("<I", data, 24)[0]
    rows = sorted((struct.unpack_from("<I", data, p + 24)[0], p) for p in range(0, first, 28))
    out = bytearray(data[:first])
    for k, (pos, p) in enumerate(rows):
        x = data[pos:rows[k + 1][0] if k + 1 < len(rows) else len(data)]
        size = struct.unpack_from("<I", data, p + 20)[0]
        if data[p:p + 20].split(b"\0")[0].decode() == name:
            x, size = b + x[size:], len(b)
        struct.pack_into("<2I", out, p + 20, size, len(out))
        out += x
    return bytes(out)


# textos verticais da abertura: viram deitados. item: (largura, altura, x, y na tela 640x480, corpo, canto do recorte de sc00_bg.bmp).
# O lugar fica no roteiro de tempo .M/.W. O vídeo é opaco (índice 0 sai preto): sobre desenho leva o próprio fundo, parado nos quadros do texto
# (tela = sc00_bg deslocado de 32, -656, medido ponto a ponto); sem canto, o fundo é preto.
DEITADOS = {"sc00_tx1.mmv": (416, 40, 112, 220, 20, None), "sc00_tx2.mmv": (296, 56, 32, 400, 18, (0, 1056))}


def deitado(b, linhas, size, corpo, fundo):
    """`.mmv` de texto vertical -> novo, deitado: um quadro por quadro original, com a mesma força de entrada e saída.
    fundo: índices (h, w) que ficam atrás do texto. O jogo ignora a paleta do .mmv: cada ponto é índice da paleta
    da cena (as 176 primeiras cores são iguais nas duas), por isso ela não muda."""
    w, h = size
    w0, h0 = struct.unpack_from("<2H", b, 2)
    pal = rgb(colors(b[6:0x406]))[:176].astype(int)
    # força do quadro = o claro do texto; o topo do sc00_tx2 tem um pedaço de rocha e fica de fora
    luz = [np.percentile(pal[np.frombuffer(f, np.uint8).reshape(h0, w0)[h0 // 4:]].mean(-1), 99.5) for f in movie(b)]
    cor = pal[1 + int(pal[1:].sum(-1).argmax())]
    im = Image.new("L", size)
    dr, f = ImageDraw.Draw(im), ImageFont.truetype(imagens.fonte("C:/Windows/Fonts/pala.ttf"), corpo)
    for k, s in enumerate(linhas):
        assert dr.textlength(s, f) <= w - 4, s
        dr.text((w / 2, h / len(linhas) * (k + .5)), s, 255, f, anchor="mm")
    cob = np.asarray(im) / 255
    out, antes = bytearray(b[:0x406]), bytearray(w * h)
    struct.pack_into("<2H", out, 2, w, h)
    for v in luz:
        alfa = cob * v / max(luz)
        px = fundo.copy()
        m = alfa > .02
        want = pal[fundo[m]] + (cor - pal[fundo[m]]) * alfa[m][:, None]
        px[m] = 1 + ((want[:, None] - pal[None, 1:]) ** 2).sum(-1).argmin(-1)
        px = px.tobytes()
        c = encode(antes, px)
        out += struct.pack("<I", len(c)) + c
        antes = bytearray(px)
    return bytes(out)


def deitados(out):
    """Depois das imagens: troca os textos verticais no DT07 de `out` e põe o lugar novo nos .M/.W."""
    tsv = {r[0]: r[7] for r in (x.split("\t") for x in (ROOT / "traducao/ed5/imagens.tsv").read_text(encoding="utf-8").splitlines()) if len(r) > 7}
    dat = Path(out) / "ED5_DT07.DAT"
    data = (dat if dat.exists() else GAME / dat.name).read_bytes()
    itens, orig = [n for n, _ in index(data)], dict(index((GAME / dat.name).read_bytes()))
    bg = np.asarray(Image.open(io.BytesIO(orig["sc00_bg.bmp"])))     # os índices, não as cores
    for n, (w, h, _, _, corpo, canto) in DEITADOS.items():
        fundo = np.full((h, w), 1, np.uint8) if canto is None else bg[canto[1]:canto[1] + h, canto[0]:canto[0] + w]
        data = swap(data, n, deitado(orig[n], tsv[f"ED5_DT07:{n}"].replace("--", "\u2014").split("{N}"), (w, h), corpo, fundo))
    dat.write_bytes(data)
    for ext in "MW":
        d = bytearray((GAME / f"ED5_DT07.{ext}").read_bytes())
        for n, (_, _, x, y, _, _) in DEITADOS.items():
            nome = b"%05d.\0" % itens.index(n)
            assert d.count(nome) == 1, n
            p = d.index(nome) + len(nome)
            assert struct.unpack_from("<i", d, p)[0] == 12, n     # chave de posição: início, fim, x0, y0, x1, y1
            struct.pack_into("<4i", d, p + 12, x, y, x, y)
        (Path(out) / f"ED5_DT07.{ext}").write_bytes(d)


def pack_entry(data, i, e):
    """Troca a entrada i de um `LB DAT`. O motor lê até 0x40000 bytes por entrada."""
    if len(e) > max(0x40000, len(imagens.entradas(data)[i])):
        raise ValueError(f"entrada {i} com {len(e)} bytes comprimida, o motor lê até {0x40000}")
    return imagens.troca(data, i, e)


def rgb(pal):
    """Paleta no formato da imagem do Pillow (768 bytes) -> matriz 256 x 3."""
    return np.frombuffer(pal, np.uint8).reshape(256, 3)


@lru_cache(None)
def shared():
    """As cores de DT09/16."""
    return colors(lbdat.unpack(lbdat.read(GAME / "ED5_DT09.DAT")[16])[0])


def abre(data, key):
    """-> (bytes onde ficam os pontos, posição de cada ponto, paleta, função que devolve o arquivo com os bytes novos)."""
    kind, item = key[:2]
    if kind == "bmp":
        b = dict(index(data))[item]
        return (bytearray(b), *imagens.bmp(b), lambda x: swap(data, item, x))
    i = int(item)
    e = imagens.entradas(data)[i]
    start = 0x140 if kind == "cell" else 0
    d, end = lbdat.unpack(e[start:])
    end += start
    if kind == "menu":
        px, k = lbdat.unpack(e[end:])
        w, h = struct.unpack_from("<2I", px)
        return (bytearray(px), 8 + np.arange(w * h).reshape(h, w), rgb(colors(d)),
                lambda x: pack_entry(data, i, e[:end] + lbdat.squeeze(x) + e[end + k:]))
    src = imagens.folha(len(d))
    if kind == "cell":
        y, x = divmod(int(key[2], 16), 16)
        src, pal = src[y * 16:y * 16 + 32, x * 16:x * 16 + 32], (bytes(48) + b"".join(e[k:k + 3] for k in range(0, 0x140, 4))).ljust(768, b"\0")
    else:
        # cor emprestada do mapa não está no pacote: sai em tons vivos, só para ler
        pal = shared() if kind == "sheet" or max(d) > 95 else bytes(v for k in range(256) for v in ((k * 37) % 256, (k * 91) % 256, (k * 151) % 256))
    return bytearray(d), src, rgb(pal), lambda x: pack_entry(data, i, e[:start] + lbdat.squeeze(x) + e[end:])


def ver(data, key):
    if key[0] not in ("mmv", "frame"):
        return imagens.cores(*abre(data, key)[:3])
    b = dict(index(data))[key[1]]
    frames = list(mmv(b))
    return np.asarray(frames[key[2]].convert("RGB") if key[0] == "frame" else sharpest(frames))


MUSICAS = {f"{n:04}" for n in range(565, 586)}
JANELAS = [("ED5_DT02.DAT", n + 30) for n in range(565, 586)]      # entradas que mudam junto (imagens.confere conta)


def montagem(data, i, pontos, pal):
    """O jogo mostra do nome de música i só as células da montagem i + 30 (16 colunas de 8 vagas; as 4 primeiras são as
    linhas 3 a 0): põe, em cada linha, da primeira à última célula com desenho. 16 é a cor do fundo."""
    cores = np.asarray(pal).reshape(-1, 3)
    tinta = (cores[np.frombuffer(bytes(pontos[:64 * 256]), np.uint8)] != cores[16]).any(-1).reshape(64, 256).any(1)
    e = imagens.entradas(data)[i + 30]
    d, end = lbdat.unpack(e)
    tab = np.frombuffer(d, "<u2").copy()
    for r in range(4):
        cheias = np.flatnonzero(tinta[16 * r:16 * r + 16])
        for c in range(16):
            tab[8 * c + 3 - r] = r * 16 + c if len(cheias) and cheias[0] <= c <= cheias[-1] else 0x7FF
    return imagens.troca(data, i + 30, lbdat.squeeze(tab.tobytes()) + e[end:])


def poe(data, key, new, tudo):
    name = f"{key[1]} {key[2:] or ''}".strip()
    if key[0] not in ("mmv", "frame"):
        buf, src, pal, close = abre(data, key)
        old = bytes(buf)
        imagens.pinta(buf, src, pal, new, name)
        if not tudo and bytes(buf) == old:
            return data
        out = close(bytes(buf))
        if key[0] == "tiles" and key[1] in MUSICAS and bytes(buf) != old:      # nomes de música do DT02
            out = montagem(out, int(key[1]), buf, pal)
        return out
    b = dict(index(data))[key[1]]
    w, h = struct.unpack_from("<2H", b, 2)
    pal, frames = rgb(colors(b[6:0x406])), list(movie(b))
    src = np.arange(w * h).reshape(h, w)
    used = np.frombuffer(b"".join(frames), np.uint8)
    out = list(frames)

    def paint(i, img):
        buf = bytearray(frames[i])
        imagens.pinta(buf, src, pal, img, f"{name} quadro {i}", used)
        return bytes(buf)
    if key[0] == "frame":
        out[key[2]] = paint(key[2], new)
    else:
        if new.shape != (2 * h + 4, w, 3):
            raise ValueError(f"{name}: o PNG tem de ter {w}x{2 * h + 4}")
        half = len(frames) // 2
        for i, rows, span in zip(pick(list(mmv(b))), (slice(0, h), slice(h + 4, None)), (range(half), range(half, len(frames)))):
            part = new[rows]
            m = (part != imagens.cores(frames[i], src, pal)).any(-1)
            if not m.any():
                continue
            # o trecho redesenhado vale para todos os quadros da metade, com 4 pontos de folga para o borrão do original
            area = np.asarray(Image.fromarray(m).convert("L").filter(ImageFilter.MaxFilter(9))).ravel() > 0
            drawn = np.frombuffer(paint(i, part), np.uint8)
            for j in span or [i]:
                out[j] = np.where(area, drawn, np.frombuffer(out[j], np.uint8)).astype(np.uint8).tobytes()
    if not tudo and out == frames:
        return data
    return swap(data, key[1], rebuild(b, out, tudo))


def poe_quadros(data, item, novos):
    """Vários quadros [(número, imagem)] do mesmo `.mmv`, com os mesmos bytes de um `poe` por quadro: lá cada um regravava o
    vídeo e o pacote inteiros; aqui só se refaz o pedaço do quadro pintado e o do seguinte, e o pacote é escrito uma vez."""
    b = dict(index(data))[item]
    w, h = struct.unpack_from("<2H", b, 2)
    pal, frames = rgb(colors(b[6:0x406])), list(movie(b))
    pedacos, fim = [], 0x406
    for (p, c), _ in zip(chunks(b), frames):
        pedacos.append(c)
        fim = p + 4 + struct.unpack_from("<I", b, p)[0]
    src = np.arange(w * h).reshape(h, w)
    contagem = np.bincount(np.frombuffer(b"".join(frames), np.uint8), minlength=256)
    mudou = False
    for i, new in novos:
        buf = bytearray(frames[i])
        imagens.pinta(buf, src, pal, new, f"{item} {(i,)} quadro {i}", contagem=contagem)
        if buf == frames[i]:
            continue
        contagem += np.bincount(buf, minlength=256) - np.bincount(np.frombuffer(frames[i], np.uint8), minlength=256)
        frames[i], mudou = bytes(buf), True
        for j in range(i, min(i + 2, len(frames))):
            antes = frames[j - 1] if j else bytes(w * h)
            got = bytearray(antes)
            frame(got, pedacos[j])
            if got != frames[j]:
                pedacos[j] = encode(antes, frames[j])
    if not mudou:
        return data
    return swap(data, item, b[:0x406] + b"".join(struct.pack("<I", len(c)) + c for c in pedacos) + b[fim:])


def confere_lote():
    """Três quadros seguidos de um vídeo: juntos saem com os mesmos bytes de um a um."""
    arq, (_, item) = next(v for n, v in LISTA.items() if v[1][0] == "mmv" and v[0] == "ED5_DT07.DAT")
    data = um = (GAME / arq).read_bytes()
    novos = []
    for i in range(3):
        key = ("frame", item, i + 5)
        novos.append((i + 5, imagens.marca(sys.modules[__name__], data, key, ver(data, key))))
        um = poe(um, key, novos[-1][1], False)
    assert um != data and poe_quadros(data, item, novos) == um, item


def poe_lote(data, itens):
    """[(chave, PNG)] de um arquivo, na ordem dos nomes; os quadros seguidos de um mesmo vídeo entram juntos."""
    for grupo, xs in groupby(itens, key=lambda x: x[0][:2] if x[0][0] == "frame" else x[0]):
        if grupo[0] == "frame":
            data = poe_quadros(data, grupo[1], [(k[2], imagens.le(p, 3)) for k, p in xs])
        else:
            for k, p in xs:
                data = poe(data, k, imagens.le(p, 3), False)
    return data


def confere_marca(old, new, key, marked):
    """Num `.mmv` o quadro mais nítido pode passar a ser outro: confere quadro a quadro."""
    if key[0] != "mmv":
        assert np.array_equal(ver(new, key), marked), key
        return
    a, b = (list(movie(dict(index(d))[key[1]])) for d in (old, new))
    w, h = struct.unpack_from("<2H", dict(index(old))[key[1]], 2)
    pal = rgb(colors(dict(index(old))[key[1]][6:0x406]))
    assert len(a) == len(b)
    far = np.ones((h, w), bool)
    far[:14, :14] = False
    for i, (x, y) in enumerate(zip(a, b)):
        x, y = (np.frombuffer(v, np.uint8).reshape(h, w) for v in (x, y))
        if i < (len(a) // 2 or 1):
            assert np.array_equal(pal[y[2:10, 2:10]], marked[2:10, 2:10]), (key, i)
            assert np.array_equal(x[far], y[far]), (key, i)
        else:
            assert np.array_equal(x, y), (key, i)


def keys():
    """{nome do PNG em work/img/ed5: (arquivo, chave)} e o mesmo para cada quadro dos `.mmv` dessa lista."""
    out, extra = {}, {}
    for r in csv.DictReader(TSV.open(encoding="utf-8"), delimiter="\t"):
        pack, item = r["arquivo"], r["entrada"]
        name, f = f"{pack}_{item.replace('.', '_').replace(':', '_')}", f"{pack}.DAT"
        if item.endswith(".mmv"):
            out[name] = f, ("mmv", item)
            n = sum(1 for _ in chunks(dict(index((GAME / f).read_bytes()))[item]))
            extra |= {f"{name}_q{i:03}": (f, ("frame", item, i)) for i in range(n)}
        elif item.endswith(".bmp"):
            out[name] = f, ("bmp", item)
        elif pack == "ED5_DT01":
            out[name] = f, ("cell", item[:4], item[5:])
        else:
            out[name] = f, ({"0002": "sheet"}.get(item, "menu") if pack == "ED5_DT09" else "tiles", item)
    out |= {f"ED5_DT09_{i}": ("ED5_DT09.DAT", ("menu", i)) for i in ("0010", "0018")}  # mapas-mundi em latim, fora do TSV
    return out, extra


LISTA, EXTRAS = keys()


def main():
    if "--quadros" in sys.argv:
        args = [a for a in sys.argv[1:] if a not in ("--quadros", "--texto")]
        out = Path(args[0]) if args else ROOT / "work" / "img" / "ed5"
        out.mkdir(parents=True, exist_ok=True)
        data = {f: (GAME / f).read_bytes() for f, _ in EXTRAS.values()}
        movies = {}
        for name, (f, (_, item, i)) in EXTRAS.items():
            if (f, item) not in movies:
                movies[f, item] = list(mmv(dict(index(data[f]))[item]))
            movies[f, item][i].convert("RGB").save(out / f"{name}.png")
        print(len(EXTRAS), "quadros em", out)
        return
    if sys.argv[1:] == ["--texto"]:
        out = ROOT / "work" / "img" / "ed5"
        want = {(r["arquivo"], r["entrada"]) for r in csv.DictReader(TSV.open(encoding="utf-8"), delimiter="\t")}
    else:
        out, want = Path(sys.argv[1]) if sys.argv[1:] else ROOT / "work" / "tmp" / "ed5" / "img", None
    out.mkdir(parents=True, exist_ok=True)
    n = 0
    for pack, item, im in all_images(want):
        im.convert("RGB").save(out / f"{pack}_{item.replace('.', '_').replace(':', '_')}.png")
        n += 1
    print(n, "imagens em", out)
    if want and n != len(want):
        sys.exit(f"faltaram {len(want) - n}")


if __name__ == "__main__":
    main()
