"""Pacotes `LB DAT` da Falcom (ED3, ED4 e ED5): ler, descomprimir e regravar.
Uso: python -I tools/lbdat.py teste            confere todos os pacotes de work/discs
     python -I tools/lbdat.py abre ARQ PASTA   grava cada entrada em PASTA/NNNN.bin
"""
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

MAGIC = b"LB DAT\x1a\0"
DISCS = Path(__file__).resolve().parent.parent / "work" / "discs"


def read(path):
    """-> lista de bytes por entrada (vazia = b''), como estão no arquivo."""
    return split(Path(path).read_bytes(), path)


def split(b, path="pacote"):
    """O mesmo que read, com o pacote já na memória."""
    if b[:8] != MAGIC:
        raise ValueError(f"{path}: não é LB DAT")
    n = struct.unpack_from("<I", b, 8)[0]
    t = struct.unpack_from(f"<{n}I", b, 16) if n else ()
    if not n or t[0] != 20 + 4 * n:
        raise ValueError(f"{path}: tabela fora do padrão")
    ends = [*t[1:], struct.unpack_from("<I", b, 16 + 4 * n)[0] or len(b)]
    # entrada sem uso tem posição 0; a anterior vai até a próxima posição válida
    nxt = len(b)
    for i in range(n - 1, -1, -1):
        if not ends[i]:
            ends[i] = nxt
        if t[i]:
            nxt = t[i]
    return [b[s:e] if s else b"" for s, e in zip(t, ends)]


def join(old, entries):
    """O pacote `old` com estas entradas. O jogo calcula o tamanho pela posição seguinte, então a vazia com posição continua com posição."""
    n = len(entries)
    pos, table = 20 + 4 * n, []
    for t, e in zip(struct.unpack_from(f"<{n + 1}I", old, 16), [*entries, b""]):
        table.append(pos if t else 0)
        pos += len(e)
    return old[:16] + struct.pack(f"<{n + 1}I", *table) + b"".join(entries)


def _copy(out, off, n):
    if not 0 < off <= len(out):
        raise ValueError(f"volta inválida: {off} de {len(out)}")
    for _ in range(n):
        out.append(out[-off])


def _mode1(c, out):
    p, off = 0, 0
    while p < len(c):
        x = c[p]
        p += 1
        if x & 0x80:
            off = (x & 0x1F) << 8 | c[p]
            p += 1
            _copy(out, off, (x >> 5 & 3) + 4)
        elif x & 0x60 == 0x60:
            _copy(out, off, x & 0x1F)
        elif x & 0x40:
            n = x & 0x0F
            if x & 0x10:
                n = n << 8 | c[p]
                p += 1
            out += c[p:p + 1] * (n + 4)
            p += 1
        else:
            n = x & 0x1F
            if x & 0x20:
                n = n << 8 | c[p]
                p += 1
            if p + n > len(c):
                raise ValueError("literal passa do bloco")
            out += c[p:p + n]
            p += n


def _mode2(c, out):
    p, bits, flags = 2, 8, c[1]

    def bit():
        nonlocal p, bits, flags
        if not bits:
            flags, bits, p = c[p] | c[p + 1] << 8, 16, p + 2
        v = flags & 1
        flags >>= 1
        bits -= 1
        return v

    def num(k):
        v = 0
        for _ in range(k):
            v = v << 1 | bit()
        return v

    while True:
        if not bit():
            out.append(c[p])
            p += 1
            continue
        if bit():
            off = num(5) << 8 | c[p]
            p += 1
            if off == 0:
                break
            if off == 1:
                if bit():
                    n = num(4) << 8 | c[p]
                    p += 1
                else:
                    n = num(4)
                out += c[p:p + 1] * (n + 14)
                p += 1
                continue
        else:
            off = c[p]
            p += 1
        for n in (2, 3, 4, 5):
            if bit():
                break
        else:
            if bit():
                n = num(3) + 6
            else:
                n = c[p] + 14
                p += 1
        _copy(out, off, n)
    if p != len(c):
        raise ValueError(f"sobrou {len(c) - p}")


def unpack(e):
    """Entrada comprimida -> dados. Blocos `u16 tamanho, dados`, e um byte 0 depois do último."""
    out, p = bytearray(), 0
    while True:
        n = struct.unpack_from("<H", e, p)[0]
        c = e[p + 2:p + n]
        if n < 3 or len(c) != n - 2:
            raise ValueError("bloco quebrado")
        # shortcut: limite de volta conferido no total, não por bloco
        (_mode1 if c[0] else _mode2)(c, out)
        p += n
        if p >= len(e) or not e[p]:
            return bytes(out), p + 1
        p += 1


def pack(data):
    """Dados -> entrada, só com literais do modo 1: abre no jogo sem precisar comprimir."""
    out = bytearray()
    parts = [data[i:i + 0x1FFF] for i in range(0, len(data), 0x1FFF)] or [b""]
    for i in range(0, len(parts), 7):
        c = b"".join(struct.pack(">H", 0x2000 | len(x)) + x for x in parts[i:i + 7])
        out += struct.pack("<H", len(c) + 2) + c + bytes([i + 7 < len(parts)])
    return bytes(out)


def squeeze(data, chunk=0x8000):
    """Como pack, mas comprimindo (modo 1): imagem só com literais não cabe na memória do jogo. Cada bloco se resolve sozinho."""
    out = bytearray()
    for i in range(0, len(data) or 1, chunk):
        d, c, last, p, lit = bytes(data[i:i + chunk]), bytearray(), {}, 0, 0

        def literal(end):
            for j in range(lit, end, 0x1FFF):
                x = d[j:min(j + 0x1FFF, end)]
                c.extend(struct.pack(">H", 0x2000 | len(x)) + x)
        while p < len(d):
            r = 1
            while r + 32 < 4099 and d.startswith(d[p:p + 1] * 32, p + r):
                r += 32
            while r < 4099 and p + r < len(d) and d[p + r] == d[p]:
                r += 1
            key, m, q = d[p:p + 4], 0, 0
            for c2 in reversed(last.get(key, ())[-24:]):
                if p - c2 > 0x1FFF:
                    break
                n = 4
                while p + n + 32 <= len(d) and d[c2 + n:c2 + n + 32] == d[p + n:p + n + 32]:
                    n += 32
                while p + n < len(d) and d[c2 + n] == d[p + n]:
                    n += 1
                if n > m and len(key) == 4:
                    m, q = n, c2
                    if m > 258:
                        break
            last.setdefault(key, []).append(p)
            if max(r, m) < 4:
                p += 1
                continue
            literal(p)
            if r >= m:
                n = r - 4
                c.extend((bytes([0x50 | n >> 8, n & 255]) if n > 15 else bytes([0x40 | n])) + d[p:p + 1])
                p += r
            else:
                off, first = p - q, min(m, 7)
                c.extend((0x80 | (first - 4) << 5 | off >> 8, off & 255))
                for rest in range(m - first, 0, -31):
                    c.append(0x60 | min(rest, 31))
                for k in range(p + 1, p + min(m, 64)):
                    last.setdefault(d[k:k + 4], []).append(k)
                p += m
            lit = p
        literal(len(d))
        out += struct.pack("<H", len(c) + 2) + c + bytes([i + chunk < len(data)])
    return bytes(out)


def _check(path):
    try:
        es = read(path)
    except ValueError as x:
        return f"{path.name}: {x}"
    good, bad, size, tails = 0, [], 0, {}
    for i, e in enumerate(es):
        if not e:
            continue
        try:
            d, end = unpack(e)
            good += 1
            size += len(d)
            tails[len(e) - end] = tails.get(len(e) - end, 0) + 1
            if len(d) < 20000 and unpack(pack(d))[0] != d:
                bad.append((i, "pack"))
        except (ValueError, IndexError, struct.error) as x:
            bad.append((i, len(e), e[:6].hex(" "), str(x)[:40]))
    return f"{path.name}: {good} ok, {size >> 10} KB, {len(bad)} fora {bad[:4]} sobras {tails}"


if __name__ == "__main__":
    if sys.argv[1] == "teste":
        files = sorted(p for p in DISCS.rglob("*.DAT") if p.stat().st_size < 1 << 28 and p.name != "MIDI.DAT")
        with ProcessPoolExecutor(6) as ex:
            print(*ex.map(_check, files), sep="\n")
    else:
        dst = Path(sys.argv[3])
        dst.mkdir(parents=True, exist_ok=True)
        for i, e in enumerate(read(sys.argv[2])):
            if e:
                (dst / f"{i:04}.bin").write_bytes(unpack(e)[0])