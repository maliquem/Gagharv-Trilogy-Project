"""Imagens do ED5 em PNG: python -X utf8 -I tools/ed5/images.py [PASTA]     (padrão: work/tmp/ed5/img, tudo)
Só as que têm texto japonês, listadas em docs/formatos/ed5_imagens.tsv, vão para work/img/ed5: --texto
Formatos: bitmap do Windows; paleta de 256 cores + (u32 largura, u32 altura, 8 bits por ponto); células de 16 x 16; `.mmv` (animação).
"""
import csv
import io
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from game import GAME, ROOT, lbdat  # noqa: E402
from PIL import Image, ImageFilter, ImageStat  # noqa: E402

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


def mmv(b):
    """`MV`, u16 largura, u16 altura, paleta 1024, quadros `u32 tamanho, dados`. Decodificador do exe: 0x472580. -> imagens"""
    w, h = struct.unpack_from("<2H", b, 2)
    px, p = bytearray(w * h), 0x406
    while p + 4 <= len(b):
        n = struct.unpack_from("<I", b, p)[0]
        c, i, o = b[p + 4:p + 4 + n], 0, 0
        while i < n and o < w * h:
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
        yield picture(w, h, px[:w * h], b[6:0x406])
        p += 4 + n


def sharpest(frames):
    """Dois quadros empilhados: o mais nítido de cada metade (o texto entra e sai borrado, e um `.mmv` pode ter dois textos)."""
    def edges(im):
        return ImageStat.Stat(im.convert("L").filter(ImageFilter.FIND_EDGES)).mean[0]
    half = len(frames) // 2
    a, b = max(frames[:half] or frames, key=edges), max(frames[half:], key=edges)
    out = Image.new("RGB", (a.width, a.height * 2 + 4), (255, 0, 255))
    out.paste(a.convert("RGB"), (0, 0))
    out.paste(b.convert("RGB"), (0, a.height + 4))
    return out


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


def main():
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
