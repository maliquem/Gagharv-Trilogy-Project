"""Grava de volta os PNGs de traducao/<jogo>/imagens. Chamado pelo tools/<jogo>/insert.py.
Cada tools/<jogo>/images.py dá: GAME; LISTA {nome exportado: (arquivo, chave)}; EXTRAS (idem, quadros que só se exportam com --quadros);
ver(dados do arquivo, chave) -> matriz do PNG; poe(dados, chave, matriz, tudo) -> dados novos (os mesmos se nada mudou).
"""
import json
import struct
from pathlib import Path

import numpy as np
from PIL import Image

import lbdat

ROOT = Path(__file__).resolve().parent.parent


def entradas(b):
    """Pacote `LB DAT` já na memória -> entradas como estão no arquivo (mesma regra de lbdat.read)."""
    n = struct.unpack_from("<I", b, 8)[0]
    parts, end = [], len(b)
    for p in reversed(struct.unpack_from(f"<{n + 1}I", b, 16)):
        parts.append(b[p:end] if p else b"")
        end = p or end
    return parts[:0:-1]


def troca(b, i, e):
    """Pacote com a entrada i trocada; vazia com posição continua com posição."""
    parts = entradas(b)
    n = len(parts)
    parts[i] = e
    out = bytearray(b[:20 + 4 * n])
    for k, x in enumerate(parts):
        if struct.unpack_from("<I", b, 16 + 4 * k)[0]:
            struct.pack_into("<I", out, 16 + 4 * k, len(out))
            out += x
    if struct.unpack_from("<I", b, 16 + 4 * n)[0]:
        struct.pack_into("<I", out, 16 + 4 * n, len(out))
    return bytes(out)


def bmp(b):
    """Bitmap de 8 bits -> (posição de cada ponto no arquivo, paleta RGB)."""
    off, head, w, h = struct.unpack_from("<2I2i", b, 10)
    if b[28] != 8 or struct.unpack_from("<I", b, 30)[0]:
        raise ValueError("bitmap que não é de 8 bits sem compressão")
    pal = np.zeros((256, 3), np.uint8)
    own = np.frombuffer(b, np.uint8, (off - 14 - head) // 4 * 4, 14 + head).reshape(-1, 4)[:, 2::-1]
    pal[:len(own)] = own
    rows = np.arange(abs(h))[::-1] if h > 0 else np.arange(-h)
    return off + rows[:, None] * ((w + 3) & ~3) + np.arange(w), pal


def folha(tamanho):
    """Peças de 16 x 16 pontos de 8 bits, 16 por linha -> posição de cada ponto (-1 = sem peça)."""
    n = tamanho // 256
    src = np.full(((n + 15) // 16 * 16, 256), -1)
    for i in range(n):
        src[i // 16 * 16:i // 16 * 16 + 16, i % 16 * 16:i % 16 * 16 + 16] = i * 256 + np.arange(256).reshape(16, 16)
    return src


def fonte(padrao):
    """A fonte de narração escolhida no imagens_finais.py (traducao/escolha.json), para o que os insert.py desenham."""
    escolha = ROOT / "traducao" / "escolha.json"
    return json.loads(escolha.read_text(encoding="utf-8"))["narracao"] if escolha.exists() else padrao


def cores(buf, src, pal):
    """A imagem como o exportador a grava. src: posição em buf de cada ponto, -1 = nenhum."""
    return pal[np.where(src >= 0, np.frombuffer(bytes(buf), np.uint8)[src], 0)]


def pinta(buf, src, pal, new, nome, usados=None, contagem=None):
    """Põe em buf os pontos de new que diferem do original, só com índices que a própria imagem já usa.
    Cor igual: o índice mais usado com ela (assim apagar com a cor do fundo dá o fundo). Cor diferente: a mais próxima, nunca a do índice 0.
    contagem: os `usados` já contados (256 posições), para quem pinta muitos quadros do mesmo vídeo."""
    old = cores(buf, src, pal)
    if new.shape != old.shape:
        raise ValueError(f"{nome}: o PNG tem de ter {old.shape[1]}x{old.shape[0]}")
    m = (new != old).any(-1)
    if not m.any():
        return
    if (src[m] < 0).any():
        raise ValueError(f"{nome}: pintou onde não há peça")
    a = np.frombuffer(buf, np.uint8)
    if contagem is None:
        idx, count = np.unique(a[src[src >= 0]] if usados is None else usados, return_counts=True)
    else:
        idx = np.flatnonzero(contagem)
        count = contagem[idx]
    idx = idx[np.argsort(-count, kind="stable")]
    near = idx[idx != 0] if (idx != 0).any() else idx
    want, inv = np.unique(new[m], axis=0, return_inverse=True)
    put, err = np.zeros(len(want), np.uint8), np.zeros(len(want), int)
    for k, c in enumerate(want.astype(int)):
        same = idx[(pal[idx] == c).all(-1)]
        put[k] = same[0] if len(same) else near[((pal[near].astype(int) - c) ** 2).sum(-1).argmin()]
        err[k] = np.abs(pal[put[k]].astype(int) - c).max()
    inv = inv.ravel()
    a[src[m]] = put[inv]
    if (a[src[m]] != put[inv]).any() or (cores(buf, src, pal)[~m] != old[~m]).any():
        raise ValueError(f"{nome}: a mesma peça aparece em mais de um lugar e foi pintada só em um deles")
    if err.any():
        print(f"aviso: {nome}: {int((err[inv] > 0).sum())} pontos mudaram para a cor mais próxima, maior erro {err.max()}")


def le(png, canais):
    return np.asarray(Image.open(png).convert("RGBA" if canais == 4 else "RGB"))


def grava(mod, jogo, out, escritos, pasta=None):
    """escritos: arquivos que o texto gravou em out nesta rodada; os demais partem do original."""
    pasta = pasta or ROOT / "traducao" / jogo / "imagens"
    pngs = sorted(pasta.glob("*.png"))
    todos = mod.LISTA | mod.EXTRAS
    if fora := [p.name for p in pngs if p.stem not in todos]:
        raise SystemExit(f"{pasta}: nome que não sei regravar: {', '.join(fora)}")
    novos, por_arquivo = {}, {}
    for p in pngs:
        f, k = todos[p.stem]
        por_arquivo.setdefault(f, []).append((k, p))
    for f, itens in por_arquivo.items():
        d = (Path(out if f in escritos else mod.GAME) / f).read_bytes()
        if hasattr(mod, "poe_lote"):
            d = mod.poe_lote(d, itens)
        else:
            for k, p in itens:
                d = mod.poe(d, k, le(p, mod.ver(d, k).shape[2]), False)
        novos[f] = d
    for f in {f for f, _ in todos.values()} - set(escritos):
        d = novos.get(f, (mod.GAME / f).read_bytes())
        # sem PNG não se grava nada; o que uma rodada anterior gravou volta ao original
        if (Path(out) / f).exists() or d != (mod.GAME / f).read_bytes():
            (Path(out) / f).parent.mkdir(parents=True, exist_ok=True)
            (Path(out) / f).write_bytes(d)
    for f in set(escritos) & set(novos):
        (Path(out) / f).write_bytes(novos[f])
    if pngs:
        print(f"{len(pngs)} imagens regravadas")


def marca(mod, d, k, im):
    """Retângulo pintado de propósito, com uma cor que a imagem já tem."""
    out = im.copy()
    if im.shape[2] == 4:
        cor = (255, 0, 0, 255)
    else:
        u = np.unique(im[:max(im.shape[0] // 2 - 2, 1)].reshape(-1, 3), axis=0).astype(int)
        u = u[u.any(1)] if u.any() else u
        cor = u[((u - im[2:10, 2:10].mean((0, 1))) ** 2).sum(-1).argmax()]
    m = np.zeros(im.shape[:2], bool)
    m[2:10, 2:10] = True
    if hasattr(mod, "area"):
        m = mod.area(d, k, m)
    out[m] = cor
    return out


def confere(mod, jogo):
    """Provas com as imagens exportadas em work/img/<jogo>."""
    pasta, tmp = ROOT / "work" / "img" / jogo, ROOT / "work" / "tmp" / "regrava" / "check" / jogo
    orig = {f: (mod.GAME / f).read_bytes() for f, _ in mod.LISTA.values()}
    iguais, mudados = dict(orig), dict(orig)
    pngs = {n: le(pasta / f"{n}.png", mod.ver(orig[f], k).shape[2]) for n, (f, k) in mod.LISTA.items()}
    for n, (f, k) in mod.LISTA.items():
        assert mod.poe(orig[f], k, pngs[n], False) == orig[f], n
        iguais[f] = mod.poe(iguais[f], k, pngs[n], True)
    for n, (f, k) in mod.LISTA.items():
        assert np.array_equal(mod.ver(iguais[f], k), pngs[n]), n
    feitos = {}
    for n, (f, k) in mod.LISTA.items():
        feitos[n] = marca(mod, orig[f], k, pngs[n])
        assert not np.array_equal(feitos[n], pngs[n]), (n, "a marca não mudou nada")
        mudados[f] = mod.poe(mudados[f], k, feitos[n], False)
    for n, (f, k) in mod.LISTA.items():
        mod.confere_marca(orig[f], mudados[f], k, feitos[n]) if hasattr(mod, "confere_marca") else None
        if not hasattr(mod, "confere_marca"):
            assert np.array_equal(mod.ver(mudados[f], k), feitos[n]), n
    packs = 0
    tmp.mkdir(parents=True, exist_ok=True)
    for f, d in mudados.items():
        if d[:8] != lbdat.MAGIC:
            continue
        for novo in (iguais[f], d):
            (tmp / Path(f).name).write_bytes(novo)
            a, b = (lbdat._check(p).split(": ", 1)[1] for p in (mod.GAME / f, tmp / Path(f).name))
            assert a.split(" ok")[0] == b.split(" ok")[0] and a.split("KB, ")[1].split(" fora")[0] == b.split("KB, ")[1].split(" fora")[0], (f, a, b)
        mexidas = sum(x != y for x, y in zip(entradas(orig[f]), entradas(d)))
        assert 0 < mexidas <= len({n for n, (g, _) in mod.LISTA.items() if g == f}) + len([k for k in getattr(mod, "JANELAS", ()) if k[0] == f]), f
        packs += 1
    print(f"imagens: {len(pngs)} regravadas sem mudança relidas iguais; {len(pngs)} com retângulo voltam com ele e o resto intacto; {packs} pacotes aceitos pelo lbdat")
