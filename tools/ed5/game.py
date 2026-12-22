"""ED5: abre os arquivos com texto e troca textos neles. Usado por extract.py e insert.py.
Cada arquivo vira um objeto com `texts` {posição: Text} e `build({posição: bytes})`.
"""
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
import lbdat  # noqa: E402
from falcom_text import HALF, HIRA, KATA, decode  # noqa: E402
from script import KIND, Text, rebuild  # noqa: E402

ROOT = HERE.parent.parent
GAME = ROOT / "work" / "game" / "ed5"
XP, CFG = "Ed5_xp.exe", "Ed5_cfg.exe"
PACKS = ("ED5_DT00", "ED5_DT03", "ED5_DT09")

TAGS = {1: "N", 3: "CLR", 4: "NEW", 6: "ITEM", 7: "GENT", 8: "RIL", 9: "NUM", 0x0A: "S20", 0x0B: "S28", 0x0C: "S36", 0x0D: "WAIT", 0x0E: "S16"}
TAGS |= {i: f"C{i:02X}" for i in range(0x0F, 0x20)}
CODE = {v: k for k, v in TAGS.items()} | {f"{i:02X}": i for i in range(1, 0x20)}
KANA = {HIRA: "｣", KATA: "｢"}
TO_HALF = {k: {c: h for c, h in zip(k + "。、・", HALF + "｡､･")} for k in KANA}


def show(raw, kata=False):
    """bytes do jogo -> texto com etiquetas."""
    s = decode(b"\xa2" + raw if kata else raw)
    if "{" in s or "}" in s:
        raise ValueError(f"chave no original: {s}")
    return re.sub(r"[\x01-\x1f]", lambda m: "{" + TAGS.get(ord(m[0]), f"{ord(m[0]):02X}") + "}", s)


def raw(s):
    """texto com etiquetas -> bytes do jogo. Hiragana e katakana em meia largura, como no original."""
    out, table = [], HIRA
    for tag, c in re.findall(r"\{(\w+)\}|(.)", s, re.S):
        if tag:
            if tag not in CODE:
                raise ValueError(f"etiqueta desconhecida {{{tag}}}")
            c = chr(CODE[tag])
        elif c in "{}@\n":  # @ liga a letra 8x8 do motor
            raise ValueError(f"letra {c!r} não pode")
        need = table if c in TO_HALF[table] else next((k for k in KANA if c in TO_HALF[k]), HIRA)
        if need != table:
            out.append(KANA[need])
            table = need
        out.append(TO_HALF[table].get(c, c))
    if table != HIRA:
        out.append("｣")
    return "".join(out).encode("cp932")


def pages(b):
    """Mensagem -> [(bytes da página, começa em katakana?)]. 02 separa páginas, e o modo de meia largura passa de uma para a outra."""
    out, kata = [], False
    for page in b.split(b"\2"):
        out.append((page, kata))
        marks = re.findall("[｢｣]", page.decode("cp932"))
        kata = marks[-1] == "｢" if marks else kata
    return out


def join(old, new):
    """Junta as páginas; `new` {número: bytes} troca algumas. Acerta o modo de letra na emenda entre página nova e velha."""
    out, kata = [], False
    for i, (page, before) in enumerate(pages(old)):
        if i in new:
            out.append((b"\xa3" if kata else b"") + new[i])
            kata = False
        else:
            out.append((b"" if kata == before else b"\xa2" if before else b"\xa3") + page)
            marks = re.findall("[｢｣]", page.decode("cp932"))
            kata = marks[-1] == "｢" if marks else before
    return b"\2".join(out)


class Table:
    """ED5_DT09: tabela de endereços u16 no começo e textos com 00 no fim. `step` = tamanho de cada linha da tabela."""
    def __init__(self, d, step=2):
        self.d, self.texts, self.refs, self.index = d, {}, {}, {}
        n = struct.unpack_from("<H", d)[0]
        for i in range(n // step):
            p = self.refs[i * step] = struct.unpack_from("<H", d, i * step)[0]
            if p not in self.texts:
                self.texts[p], self.index[p] = Text(p, d.index(0, p), 0), i

    def build(self, new):
        return rebuild(self.d, self.texts, self.refs, new)


class Fixed:
    """ED5_DT09 30: caderno de monstros. O motor escreve nível, elemento e número em cima da linha: nome de 12 bytes exatos."""
    def __init__(self, d):
        self.d, self.texts, self.index = d, {}, {}
        for i in range(struct.unpack_from("<H", d)[0] // 2):
            p = struct.unpack_from("<H", d, 2 * i)[0] + 9
            self.texts[p], self.index[p] = Text(p, p + len(d[p:p + 12].rstrip(b" ")), 0x90), i

    def build(self, new):
        out = bytearray(self.d)
        for p, b in new.items():
            if len(b) > 12:
                raise ValueError(f"nome de monstro com {len(b)} bytes, limite 12: {b!r}")
            out[p:p + 12] = b.ljust(12)
        return bytes(out)


class Exe:
    """Textos do executável, achados por quem aponta para eles. Texto maior vai para uma seção nova e quem apontava é corrigido."""
    BASE = 0x400000
    # faixas de .data com texto; fora delas só há números e sobra do compilador
    AREAS = {XP: ((0x4B1200, 0x4B1330), (0x4B1338, 0x4B14B0), (0x4B1B20, 0x4B1C00), (0x4B2BD8, 0x4B2BFC), (0x4B2F78, 0x4B3150), (0x4B320C, 0x4B3324), (0x4BBEBC, 0x4BE4F0),
                  (0x4BE830, 0x4BECE8), (0x4BEE5C, 0x4BF130), (0x4BF2B8, 0x4BFAFC), (0x4BFCCC, 0x4BFCD8), (0x4BFE70, 0x4BFE84), (0x4C0018, 0x4C0030),
                  (0x4C0118, 0x4C0278), (0x4C0500, 0x4C0944), (0x4C1A54, 0x4C1B60)),
             CFG: ((0x40A030, 0x40A160),)}
    INSIDE = {0x4C0170: 35}  # sem ponteiro: vai junto na cópia da ficha de save vazia (0x47A8D5); não pode crescer

    def __init__(self, d, name):
        self.d, self.name, self.texts, self.refs, self.slot = d, name, {}, {}, {}
        for lo, hi in self.AREAS[name]:
            for m in re.finditer(rb"[^\0]+", d[lo - self.BASE:hi - self.BASE]):
                a, b = lo + m.start(), m[0]
                try:
                    s = decode(b)
                except UnicodeDecodeError:
                    continue
                if not re.search("[\u3040-\u30ff\u4e00-\u9fff\uff01-\uff5e\u2160-\u216f]", s):
                    continue
                p, e = a - self.BASE, a - self.BASE + len(b)
                z = e
                while not d[z + 1]:
                    z += 1
                at = [w.start() for w in re.finditer(re.escape(struct.pack("<I", a)), d)]
                if at:
                    self.texts[p], self.refs[p], self.slot[p] = Text(p, e, 0), at, z - p
        if name == CFG:
            self.dialog()
            return
        for va, room in self.INSIDE.items():
            p = va - self.BASE
            self.texts[p], self.refs[p], self.slot[p] = Text(p, d.index(0, p), 0), [], room

    def dialog(self):
        """Diálogo do configurador (recurso 5 e 240): textos em posição própria, refeitos inteiros."""
        self.dlg = {}
        for kind, data in resources(self.d):
            if kind not in (5, 240):
                continue
            p = struct.unpack_from("<2I", self.d, data)
            a, parts = p[0] - self.delta(p[0]), []
            for q, n, u16 in (dlg_texts if kind == 5 else init_texts)(self.d, a):
                self.texts[q] = Text(q, q + n, 5)
                parts.append((q, n, u16))
            self.dlg[data] = (a, p[1], parts, kind)

    def delta(self, rva):
        """rva -> quanto tirar para virar posição no arquivo."""
        for _, _, va, size, off in sections(self.d):
            if va <= rva < va + size:
                return va - off
        raise ValueError(hex(rva))

    def text(self, p):
        b = self.d[p:self.texts[p].end]
        return b.decode("utf-16le").encode("cp932") if self.wide(p) else b

    def wide(self, p):
        return any(p == q and u for *_, parts, k in getattr(self, "dlg", {}).values() for q, n, u in parts)

    def show(self, p):
        """O configurador usa a letra do Windows: meia largura ali é katakana mesmo."""
        return self.text(p).decode("cp932") if self.name == CFG else show(self.text(p))

    def raw(self, s):
        return s.encode("cp932") if self.name == CFG else raw(s)

    def build(self, new):
        new = {p: b for p, b in new.items() if b != self.text(p)}
        out, extra = bytearray(self.d), bytearray()
        va = new_va(self.d)
        for p, b in new.items():
            if p not in self.refs:
                continue
            if len(b) <= self.slot[p]:
                out[p:p + self.slot[p]] = b.ljust(self.slot[p], b"\0")
            elif not self.refs[p]:
                raise ValueError(f"{p + self.BASE:06x}: texto de {len(b)} bytes, cabem {self.slot[p]}")
            else:
                for r in self.refs[p]:
                    struct.pack_into("<I", out, r, self.BASE + va + len(extra))
                extra += b + b"\0"
        for data, (a, size, parts, kind) in getattr(self, "dlg", {}).items():
            if not any(q in new for q, _, _ in parts):
                continue
            blob = (dlg_build if kind == 5 else init_build)(self.d[a:a + size], a, parts, new)
            extra += b"\0" * (-len(extra) % 4)
            struct.pack_into("<2I", out, data, va + len(extra), len(blob))
            extra += blob
        return add_section(bytes(out), extra) if extra else bytes(out)

    def reread(self, d):
        """Os mesmos textos no executável regravado, achados por quem aponta: {posição original: bytes}."""
        got = {}
        for p, at in self.refs.items():
            vas = {struct.unpack_from("<I", d, r)[0] - self.BASE for r in at} or {p}
            q, = vas
            q -= next(v - o for _, _, v, s, o in sections(d) if v <= q < v + s)
            got[p] = d[q:d.index(0, q)]
        if self.name == CFG:
            again = Exe(d, CFG)
            for (_, _, old, _), (_, _, now, _) in zip(self.dlg.values(), again.dlg.values()):
                got |= {q: again.text(r) for (q, *_), (r, *_) in zip(old, now)}
        return got


def sections(d):
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    n, opt = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
    for i in range(n):
        p = pe + 24 + opt + 40 * i
        size, va, rsize, off = struct.unpack_from("<4I", d, p + 8)
        yield p, d[p:p + 8], va, max(size, rsize), off


def new_va(d):
    return max((v + s + 0xFFF) & ~0xFFF for _, _, v, s, _ in sections(d))


def add_section(d, extra):
    d, pe = bytearray(d), struct.unpack_from("<I", d, 0x3C)[0]
    p = max(q for q, *_ in sections(d)) + 40
    if p + 40 > min(o for *_, o in sections(d) if o) or any(d[p:p + 40]):
        raise ValueError("sem lugar para mais uma seção no cabeçalho")
    va, d = new_va(d), d + b"\0" * (-len(d) % 0x1000)
    size = (len(extra) + 0xFFF) & ~0xFFF
    struct.pack_into("<8s4I12xI", d, p, b".trad", size, va, size, len(d), 0x40000040)
    struct.pack_into("<H", d, pe + 6, struct.unpack_from("<H", d, pe + 6)[0] + 1)
    struct.pack_into("<I", d, pe + 24 + 56, va + size)
    return bytes(d + extra.ljust(size, b"\0"))


def resources(d):
    """(tipo, posição do registro de dados) de cada recurso."""
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    rva = struct.unpack_from("<I", d, pe + 24 + 96 + 16)[0]
    base = next(o for _, _, v, _, o in sections(d) if v == rva)

    def walk(o, kind):
        a, b = struct.unpack_from("<2H", d, base + o + 12)
        for i in range(a + b):
            nm, off = struct.unpack_from("<2I", d, base + o + 16 + 8 * i)
            if off >> 31:
                yield from walk(off & 0x7FFFFFFF, kind or nm)
            else:
                yield kind, base + off
    yield from walk(0, 0)


def _z16(d, p):
    q = p
    while d[q] | d[q + 1]:
        q += 2
    return q


def dlg_items(d, a):
    """DLGTEMPLATEEX: onde fica cada texto; e onde cada controle começa e acaba, para refazer o alinhamento de 4."""
    n, p, texts, spans = struct.unpack_from("<H", d, a + 16)[0], a + 26, [], []

    def field(p, text):
        if d[p:p + 2] == b"\xff\xff":
            return p + 4
        q = _z16(d, p)
        if text and q > p:
            texts.append((p, q - p, True))
        return q + 2
    p = field(field(p, False), False)
    p = field(p, True)
    if struct.unpack_from("<I", d, a + 12)[0] & 0x40:  # DS_SETFONT
        p = _z16(d, p + 6) + 2
    spans.append((a, p))
    for _ in range(n):
        p += -(p - a) % 4
        start = p
        p = field(field(p + 24, False), True)
        p += 2 + struct.unpack_from("<H", d, p)[0]
        spans.append((start, p))
    return texts, spans


def dlg_texts(d, a):
    return dlg_items(d, a)[0]


def dlg_build(b, a, parts, new):
    out = bytearray()
    for x, y in dlg_items(b, 0)[1]:
        out += b"\0" * (-len(out) % 4)
        for q, n, _ in parts:
            if x <= q - a < y and q in new:
                out += b[x:q - a] + new[q].decode("cp932").encode("utf-16le")
                x = q - a + n
        out += b[x:y]
    return bytes(out)


def init_texts(d, a):
    """RT_DLGINIT: linhas prontas das caixas de escolha. u16 controle, u16 mensagem, u32 tamanho, texto CP932 com 00."""
    p, out = a, []
    while struct.unpack_from("<H", d, p)[0]:
        n = struct.unpack_from("<I", d, p + 4)[0]
        out.append((p + 8, n - 1, False))
        p += 8 + n
    return out


def init_build(b, a, parts, new):
    out = bytearray()
    for q, n, _ in parts:
        t = new.get(q, b[q - a:q - a + n])
        out += b[q - a - 8:q - a - 4] + struct.pack("<I", len(t) + 1) + t + b"\0"
    return bytes(out + b"\0\0")


def script_kind(pack, i, d):
    if pack == "ED5_DT03":
        return "batalha"
    return "lib" if d[:2] == b"\x03\x80" or i == 147 else "mapa"  # 147 é biblioteca que começa por texto


def load_entry(pack, i, d):
    """Entrada aberta -> objeto com textos, ou None se não tem texto."""
    if pack == "ED5_DT09":
        return Fixed(d) if i == 30 else Table(d, 6 if i == 0 else 2) if i in (0, 7, 8, 15) else None
    kind = script_kind(pack, i, d)
    s = KIND[kind](d)
    s.kind, s.live = kind, set(s.texts)
    if kind != "batalha":
        s.rest()
    return s


def load_all(root=GAME):
    """{(arquivo, entrada): objeto}, {arquivo: entradas cruas}. Executáveis têm entrada None."""
    objs, packs = {}, {}
    for pack in PACKS:
        packs[pack] = lbdat.read(root / f"{pack}.DAT")
        for i, e in enumerate(packs[pack]):
            if e and (pack != "ED5_DT09" or i in (0, 7, 8, 15, 30)):
                objs[pack, i] = load_entry(pack, i, lbdat.unpack(e)[0])
    for name in (XP, CFG):
        objs[name, None] = Exe((root / name).read_bytes(), name)
    return objs, packs
