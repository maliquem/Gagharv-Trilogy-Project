"""Roteiros do ED3 (白き魔女): leitura e regravação. Usado por extract.py e insert.py.
Tabela de comandos lida do executável: 0x459094, um ponteiro por comando.
"""
import re
import struct
import sys
from collections import namedtuple
from functools import lru_cache
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import falcom_text  # noqa: E402
import lbdat  # noqa: E402

GAME = ROOT / "work" / "game" / "ed3"
OUT = ROOT / "traducao" / "ed3" / "extracted"

# b byte, w u16, o operando, e expressão, p ponteiro para código, S ponteiro para texto,
# D ponteiro para dados, t texto até 00, m opções (01 separa, 00 fecha), q opções com um byte depois do 01
# n contagem e tantos bytes, u texto com 01 antes de cada quebra. x encerra o roteiro. O resto da linha é o que o comando faz.
OPS = {
    0x01: "ep", 0x02: "p", 0x03: "ew*", 0x04: "e", 0x05: "be", 0x06: "we", 0x07: "p", 0x08: "o", 0x09: "",
    0x0A: "o", 0x0B: "o", 0x0C: "", 0x0D: "", 0x0E: "p", 0x0F: "t", 0x10: "", 0x11: "", 0x12: "S", 0x13: "b",
    0x14: "bwbbx", 0x15: "t", 0x16: "bb", 0x17: "o", 0x18: "", 0x19: "", 0x1A: "", 0x1B: "w", 0x1C: "",
    0x1D: "bb", 0x1E: "b", 0x1F: "", 0x20: "", 0x21: "p", 0x22: "w", 0x23: "bb", 0x24: "wbb", 0x25: "bbbb",
    0x26: "bbbb", 0x27: "bbbb", 0x28: "x", 0x29: "", 0x2A: "", 0x2B: "", 0x2C: "w", 0x2D: "", 0x2E: "bb",
    0x2F: "bbbb", 0x30: "owbb", 0x31: "", 0x32: "bb", 0x33: "bbb", 0x34: "b", 0x35: "bn", 0x36: "b", 0x37: "b",
    0x38: "b", 0x39: "b", 0x3A: "ob", 0x3B: "bbbbm", 0x3C: "bo", 0x3D: "bo", 0x3E: "bo", 0x3F: "bo", 0x40: "o",
    0x41: "w", 0x42: "bbb", 0x43: "b", 0x44: "b", 0x45: "b", 0x46: "w", 0x47: "ww", 0x48: "b", 0x49: "bbbbbb",
    0x4A: "", 0x4B: "", 0x4C: "b" * 25, 0x4D: "b", 0x4E: "b", 0x4F: "", 0x50: "w", 0x51: "", 0x52: "bb",
    0x53: "b", 0x54: "b", 0x55: "b", 0x56: "", 0x57: "bbbbbq", 0x58: "o", 0x59: "b", 0x5A: "b", 0x5B: "oowbb",
    0x5C: "bu", 0x5D: "", 0x5E: "", 0x5F: "w", 0x60: "bb", 0x61: "wo", 0x62: "bb", 0x63: "bbm", 0x64: "x",
    0x65: "bbb", 0x66: "", 0x67: "bbbb", 0x68: "", 0x69: "bbbbbww", 0x6A: "", 0x6B: "bbb", 0x6C: "wbbbb",
    0x6D: "b", 0x6E: "bbb", 0x6F: "b", 0x70: "b", 0x71: "bb", 0x72: "bb", 0x73: "b", 0x74: "b", 0x75: "bbbbbb",
    0x76: "b", 0x77: "bb", 0x78: "bb", 0x79: "b", 0x7A: "b", 0x7B: "b", 0x7C: "b", 0x7D: "b", 0x7E: "b",
    0x7F: "b", 0x80: "b", 0x81: "b", 0x82: "b", 0x83: "b", 0x84: "b", 0x85: "b", 0x86: "b", 0x87: "b",
    0x88: "bb", 0x89: "b", 0x8A: "bb", 0x8B: "b", 0x8C: "b", 0x8D: "b", 0x8E: "", 0x8F: "", 0x90: "bDb",
    0x91: "D", 0x92: "b", 0x93: "bbb", 0x94: "S", 0x95: "w", 0x96: "wbbb", 0x97: "bbb", 0x98: "bb", 0x99: "bb",
    0x9A: "", 0x9B: "b", 0x9C: "bbbbb", 0x9D: "bbbb", 0x9E: "b", 0xA0: "b", 0xA1: "b", 0xA2: "b", 0xA3: "",
    0xA4: "bb", 0xA5: "", 0xA6: "", 0xA7: "b", 0xA8: "b",
}
DSIZE = {0x90: 25, 0x91: 16}
STOP = {0x02, 0x03, 0x14, 0x28, 0x64}
Ins = namedtuple("Ins", "pos op args end")   # args: lista de (tipo, posição, valor)


def u16(b, p):
    return b[p] | b[p + 1] << 8


def operand(b, p):
    """0x438BD0 -> (é número?, valor, fim)."""
    c = b[p]
    if c < 0x80:
        return c < 0x60, (c if c < 0x60 else c - 0x60), p + 1
    if c & 0x60 == 0x60:
        return True, u16(b, p + 1), p + 3
    if c & 0x40:
        return True, (c & 0x1F) << 8 | b[p + 1], p + 2
    return True, ("mem", (c & 0x1F) << 8 | b[p + 1], c >> 5 & 1), p + 2


def expr(b, p):
    """0x438C90: pilha pós-fixa. Termina nos operadores 00 (valor) e 12 a 1A (atribuições)."""
    out = []
    while True:
        num, v, p = operand(b, p)
        out.append(v if num else f"op{v:02x}")
        if not num and (v == 0 or 0x12 <= v <= 0x1A):
            return out, p


def text_end(b, p):
    return b.index(0, p) + 1


def decode(b, pos):
    """Um comando na posição pos -> Ins."""
    op = b[pos]
    p, args = pos + 1, []
    if op not in OPS:
        raise ValueError(f"comando {op:02x} em {pos:04x}")
    for k in OPS[op]:
        s = p
        if k == "b":
            v, p = b[p], p + 1
        elif k in "wpSD":
            v, p = u16(b, p), p + 2
        elif k == "o":
            _, v, p = operand(b, p)
        elif k == "e":
            v, p = expr(b, p)
        elif k == "*":
            n = args[-1][2]
            for _ in range(n):
                args.append(("w", p, u16(b, p)))
                args.append(("p", p + 2, u16(b, p + 2)))
                p += 4
            args.append(("p", p, u16(b, p)))
            p += 2
            continue
        elif k == "q":
            while b[p]:
                p += 2 if b[p] == 1 else 1
            v, p = b[s:p], p + 1
        elif k in "tmu":
            p = text_end(b, p)
            v = b[s:p - 1]
        elif k == "n":
            p += 1 + b[p]
            v = b[s + 1:p]
        elif k == "x":
            continue
        args.append((k, s, v))
    if p > len(b):
        raise ValueError(f"passa do fim em {pos:04x}")
    return Ins(pos, op, args, p)


def roots(b, kind):
    """Ponteiros do cabeçalho -> (códigos, textos, listas de imagem), cada item é a posição do u16."""
    code, text, imgs = [], [], []

    def table(first, n, out):
        out += [first + 2 * i for i in range(n)]

    if kind == "mapa":
        code += [8, 10, 12]
        text += [26]
        n = u16(b, 16)
        table(u16(b, 18), n - 1, code)
        table(u16(b, 20), n - 1, code)
        code += [u16(b, 22) + 8 * i + 6 for i in range(u16(b, 24))]
        entry, size = 28, 14
    elif kind == "batalha":
        code += [2, 4]
        entry, size = 10, 8
    else:
        return code, text, imgs
    # tabela de entradas sem contagem: acaba onde começa o primeiro bloco apontado
    ends = [u16(b, p) for p in [*code, *text] if u16(b, p) >= entry]
    ends += [u16(b, p) for p in ((14, 18, 20, 22) if kind == "mapa" else (6, 8)) if u16(b, p) >= entry]
    end = min(ends)
    while entry + size <= end:
        for p in (entry + size - 4, entry + size - 2):
            imgs.append(p)
            end = min(end, u16(b, p))
        entry += size
    return code, text, imgs


@lru_cache(None)
def walk(b, kind):
    """-> (comandos por posição, ponteiros {posição: tipo}, trechos conhecidos [(início, fim, nome)])."""
    if kind in LISTS.values():
        # lista de posições no começo; `rotulos` tem x, y e largura antes de cada posição
        step, n = (2, 32) if kind == "descricoes" else (8, next(i for i in range(len(b)) if not any(b[8 * i:8 * i + 8])))
        ptrs = {step * i + step - 2: "s" for i in range(n)}
        return {}, ptrs, [(0, step * n, "tabela"), *((u16(b, p), text_end(b, u16(b, p)), "nome") for p in ptrs)]
    code, text, imgs = roots(b, kind)
    ins, ptrs, spans, todo = {}, {}, [], []

    def link(p, k):
        ptrs[p] = k
        t = u16(b, p)
        if k == "p":
            if t and not (kind == "mapa" and t & 0x8000):
                if t >= len(b):
                    raise ValueError(f"ponteiro {t:04x} em {p:04x}")
                todo.append(t)
        elif k == "S":
            spans.append((t, text_end(b, t), "nome"))
        elif k == "I":
            e = t
            while b[e] != 0xFF:
                e += 4
            spans.append((t, e + 2, "imagens"))

    if kind == "mapa":
        n = u16(b, 16)
        for p in (14, 18, 20, 22):
            ptrs[p] = "T"
        spans += [(0, 28, "cabeçalho"), (u16(b, 14), u16(b, 14) + 16 * n, "npcs"),
                  (u16(b, 22), u16(b, 22) + 8 * u16(b, 24), "gatilhos")]
        spans += [(u16(b, p), u16(b, p) + 2 * (n - 1), "tabela") for p in (18, 20)]
    elif kind == "batalha":
        ptrs[6] = ptrs[8] = "T"
        spans.append((0, 10, "cabeçalho"))
    else:
        todo.append(0)
    if imgs:
        spans.append((imgs[0] - (10 if kind == "mapa" else 4), imgs[-1] + 2, "entradas"))
    for p in code:
        link(p, "p")
    for p in text:
        link(p, "S")
    for p in imgs:
        link(p, "I")
    if kind == "batalha":
        battle_tables(b, link, spans)
    while todo:
        pos = todo.pop()
        while pos not in ins:
            if b[pos] == 0:
                spans.append((pos, pos + 1, "fim"))
                break
            i = ins[pos] = decode(b, pos)
            for k, p, v in i.args:
                if k in "pS":
                    link(p, k)
                elif k == "D":
                    ptrs[p] = "D"
                    spans.append((v, v + DSIZE[i.op], "dados"))
            if i.op in STOP:
                break
            pos = i.end
    return ins, ptrs, spans + [(i.pos, i.end, f"{i.op:02x}") for i in ins.values()]


def battle_tables(b, link, spans):
    """Nomes (+6) e roteiros de inimigo (+8): uma entrada por tipo de inimigo, sem contagem."""
    names, ai = u16(b, 6), u16(b, 8)
    n = (names - ai) // 2 if names > ai else None
    for start, k in ((ai, "p"), (names, "S")):
        first = min([n * 2 + start] if n else [len(b)], default=0)
        p, end = start, first
        while p < end:
            if k == "S":
                end = min(end, max(u16(b, p), p + 2)) if u16(b, p) else end
            link(p, k)
            p += 2
        spans.append((start, p, "tabela"))


# ---- textos do executável: base fixa 0x400000, sem relocação, posição no arquivo = endereço - base
BASE, EXE_FIRST, EXE_LAST = 0x400000, 0x4521D0, 0x459490
FIXED = {0x452384: 18, 0x452398: 18}   # copiados com tamanho fixo pelo código (0x40C631 e 0x40C773): ficam no lugar
JP = re.compile(r"[ぁ-んァ-ヶ一-龠ｦ-ﾝ]")


def exe_strings(b):
    """-> [(endereço, bytes, [endereços dos ponteiros])]: textos em japonês que alguém aponta."""
    refs = {}
    for o in range(len(b) - 3):
        v = struct.unpack_from("<I", b, o)[0]
        if EXE_FIRST <= v < EXE_LAST:
            refs.setdefault(v, []).append(o + BASE)
    out = []
    for a in sorted(refs):
        o = a - BASE
        s = b[o:b.index(0, o)]
        # ponteiro ou número de ponto flutuante que por acaso parece texto; texto apontado no meio
        if b[o - 1] or len(s) < 2 or BASE <= struct.unpack_from("<I", b, o)[0] < 0x4D4000:
            continue
        try:
            t = s.decode("cp932")
        except UnicodeDecodeError:
            continue
        wide = any(ord(c) > 0x3000 and not "｡" <= c <= "ﾟ" for c in t)
        if JP.search(t) and (wide or t == " ﾅｼ" or 0x4533C4 <= a < 0x453424):   # a última faixa são os países
            out.append((a, s, refs[a]))
    return out


# ---- pacotes
def pack_path(folder, k):
    return Path(folder) / f"ED3_DT{k:02}.DAT"


def write_pack(path, original, entries):
    """Regrava o pacote. O jogo calcula o tamanho pela posição seguinte, então a vazia com posição continua com posição."""
    n = struct.unpack_from("<I", original, 8)[0]
    old, pos, table = struct.unpack_from(f"<{n + 1}I", original, 16), 20 + 4 * n, []
    for t, e in zip(old, [*entries, b""]):
        table.append(pos if t else 0)
        pos += len(e)
    Path(path).write_bytes(original[:16] + struct.pack(f"<{n + 1}I", *table) + b"".join(entries))


# ---- quais entradas são roteiro. Em DT00 a DT08 o tipo sai da leitura; o resto não tem cabeçalho que o diga
DIRECT = {0x1036, 0xC004, *range(0xC006, 0xC014), *range(0xC067, 0xC06F)}
LISTS = {0xC06F: "descricoes", 0xC070: "rotulos"}
ROUND = {0x104C, 0x4000}   # roteiros de mapa com tamanho múltiplo de 128, igual às tabelas de sprite


@lru_cache(None)
def kind_of(b, fid):
    if fid in DIRECT:
        return "direto"
    if fid in LISTS:
        return LISTS[fid]
    if fid >> 12 > 8 or not 20 < len(b) < 0x8000 or (len(b) % 128 == 0 and fid not in ROUND):
        return None
    best = None
    for kind in ("mapa", "batalha"):
        try:
            spans = walk(b, kind)[2]
        except (ValueError, IndexError):
            continue
        seen = bytearray(len(b))
        for s, e, _ in spans:
            seen[s:e] = b"\1" * (e - s)
        lost = len(b) - sum(seen[:len(b)])
        if lost < len(b) / 2 and (best is None or lost < best[0]):
            best = lost, kind
    return best and best[1]


# ---- textos de um roteiro
TAGS = {1: "N", 4: "ITEM", 5: "PRECO", 6: "MEIO_PRECO", 7: "NUM", 8: "MAGIA", 9: "LIMPA", 10: "F16", 11: "F24", 12: "F32"}
CODES = {v: k for k, v in TAGS.items()}
WAIT = {2, 3}   # fim de página: 02 espera a tecla, 03 não espera


def split_codes(raw):
    """-> [(posição, código ou None, bytes)]: separa códigos de um byte dos trechos de texto."""
    out, p, s = [], 0, 0
    while p < len(raw):
        c = raw[p]
        if c < 0x20 or c == 0x7C:
            if s < p:
                out.append((s, None, raw[s:p]))
            out.append((p, c, raw[p:p + 1]))
            s = p = p + 1
        else:
            p += 2 if 0x81 <= c < 0xA0 or c >= 0xE0 else 1
    if s < p:
        out.append((s, None, raw[s:p]))
    return out


def to_text(raw, kata=False):
    """bytes -> (texto normal com etiquetas, ainda em katakana?). O modo katakana atravessa códigos."""
    out = []
    for _, code, part in split_codes(raw):
        if code is not None:
            out.append("{%s}" % TAGS.get(code, f"x{code:02X}"))
            continue
        out.append(falcom_text.decode((b"\xa2" if kata else b"") + part))
        last = max(part.rfind(b"\xa2"), part.rfind(b"\xa3"))
        # A2 e A3 também são segundo byte de kanji: só vale o que o decodificador trocou
        if last >= 0:
            t = part.decode("cp932")
            a, z = t.rfind("｢"), t.rfind("｣")
            kata = a > z if max(a, z) >= 0 else kata
    return "".join(out), kata


def to_bytes(text):
    """texto com etiquetas -> bytes. Letra comum sai em ASCII ou CP932."""
    out = bytearray()
    for part in re.split(r"(\{\w+\})", text):
        if re.fullmatch(r"\{\w+\}", part):
            n = part[1:-1]
            if n not in CODES and not re.fullmatch(r"x[0-9A-F]{2}", n):
                raise ValueError(f"etiqueta desconhecida {part}")
            out.append(CODES[n] if n in CODES else int(n[1:], 16))
        else:
            if re.search(r"[\x00-\x1f|{}｢｣]", part):
                raise ValueError(f"letra que o jogo não desenha em {part!r}")
            out += part.encode("cp932")
    return bytes(out)


SYM = {2: "==", 3: "!=", 4: ">", 5: "<", 7: "&&", 8: "&", 9: "|", 10: "+", 11: "-", 13: "^", 14: "*", 15: "/", 16: "%"}


def show(e):
    """Expressão pós-fixa -> texto. F = marca do jogo, M = memória do jogo, V = variável do personagem."""
    st = []
    for x in e:
        if isinstance(x, tuple):
            st.append(f"M{x[1]:X}")
        elif not isinstance(x, str):
            st.append(str(x))
        elif x == "op00" or not st:
            continue
        elif int(x[2:], 16) in SYM and len(st) > 1:
            z = st.pop()
            st.append(f"({st.pop()} {SYM[int(x[2:], 16)]} {z})")
        else:
            st.append({"op01": "F", "op06": "!", "op0c": "-", "op11": "V"}.get(x, x) + st.pop())
    return st[-1] if st else "?"


def entry_points(b, kind):
    """-> [(posição do ponteiro, nome do que dispara o trecho)] na ordem do cabeçalho."""
    if kind == "mapa":
        n = u16(b, 16)
        out = [(8, "evento 8"), (10, "evento A"), (12, "evento C")]
        out += [(u16(b, 22) + 8 * i + 6, f"gatilho {i}") for i in range(u16(b, 24))]
        out += [(u16(b, 18) + 2 * i, f"movimento {i + 1}") for i in range(n - 1)]
        return out + [(u16(b, 20) + 2 * i, f"conversa {i + 1}") for i in range(n - 1)]
    if kind == "batalha":
        ptrs = walk(b, kind)[1]
        ai = [p for p in sorted(ptrs) if ptrs[p] == "p" and p >= u16(b, 8)]
        ai = [p for i, p in enumerate(ai) if p == u16(b, 8) + 2 * i]
        return [(4, "início da batalha"), (2, "vitória"), *((p, f"inimigo {i}") for i, p in enumerate(ai))]
    return [(None, "início")]


Unit = namedtuple("Unit", "start end raw text what speaker group cond op")


@lru_cache(None)
def units(b, kind):
    """Todos os textos alcançáveis -> [Unit]. what: fala, nome, opcao, inimigo, grupo, mapa, descricao, rotulo."""
    ins, ptrs, spans = walk(b, kind)
    out = {}

    def add(s, e, what, op=0, speaker="", group="", cond=(), text=None):
        if e > s and s not in out:
            out[s] = Unit(s, e, b[s:e], text if text is not None else to_text(b[s:e])[0], what, speaker, group, cond, op)

    state, order = {}, []
    for at, name in entry_points(b, kind):
        first = 0 if at is None else u16(b, at)
        if first in state or at is not None and first not in ins:
            continue
        todo = [(first, "", ())]
        while todo:
            pos, who, cond = todo.pop()
            if pos not in ins:
                continue
            i = ins[pos]
            if pos in state:
                old = state[pos]
                k = 0
                while k < min(len(old[1]), len(cond)) and old[1][k] == cond[k]:
                    k += 1
                if k == len(old[1]) or old[2] != name:
                    continue
                who, cond = old[0], cond[:k]   # caminhos que se juntam: fica só a condição comum
            else:
                order.append(pos)
            state[pos] = (who, cond, name)
            if i.op == 0x12:
                t = i.args[0][2]
                who = to_text(b[t:text_end(b, t) - 1])[0]
            elif i.op == 0x13:
                who = CAST[i.args[0][2]]
            elif i.op == 0x15:
                who = to_text(i.args[0][2])[0]
            elif i.op in (0x10, 0x1F, 0x20, 0x54) or i.op == 0x0F and any(c == 0x14 for _, c, _ in split_codes(i.args[0][2])):
                who = ""   # janela nova ou narração: ninguém fala, até o próximo comando de nome
            if i.op == 0x01:
                c = show(i.args[0][2])
                nexts = [(i.args[1][2], who, cond + (f"!{c}",)), (i.end, who, cond + (c,))]
            elif i.op == 0x03:
                c, n = show(i.args[0][2]), i.args[1][2]
                nexts = [(i.args[-1][2], who, cond + (f"{c} outro",))]
                nexts += [(i.args[3 + 2 * j][2], who, cond + (f"{c} == {i.args[2 + 2 * j][2]}",)) for j in range(n)][::-1]
            else:
                nexts = [(i.end, who, cond)] if i.op not in STOP else []
                nexts += [(v, who, cond) for k, _, v in i.args if k == "p"]
            todo += nexts
    for pos in sorted(ins):
        i = ins[pos]
        who, cond, name = state.get(pos, ("", (), "outro"))
        for k, s, v in i.args:
            if k == "t" and i.op == 0x0F:
                kata = False
                a = 0
                tale = next((p for p, c, _ in split_codes(v) if c == 0x14), len(v) + 1)
                for p, c, _ in [*split_codes(v), (len(v), 2, b"")]:
                    if c in WAIT:
                        t, kata = to_text(v[a:p], kata)
                        add(s + a, s + p, "fala", i.op, who if p < tale else "", name, cond, t)
                        a = p + 1
            elif k == "t":
                add(s, s + len(v), "nome", i.op, "", name, cond)
            elif k == "u":
                add(s, s + len(v), "opcao", i.op, who, name, cond)
            elif k in "mq":
                a = 0
                for p, c, _ in [*split_codes(v), (len(v), 1, b"")]:
                    if c == 1 and p >= a:
                        add(s + a, s + p, "opcao", i.op, who, name, cond)
                        a = p + (2 if k == "q" else 1)
            elif k == "S":
                add(v, text_end(b, v) - 1, "nome" if i.op == 0x12 else "grupo", i.op, "", name, cond)
    for p, k in ptrs.items():
        if k in ("S", "s"):
            t = u16(b, p)
            what = {"mapa": "mapa", "batalha": "inimigo", "descricoes": "descricao", "rotulos": "rotulo"}.get(kind, "nome")
            add(t, text_end(b, t) - 1, what)
    us = sorted(out.values(), key=lambda u: u.start)
    for x, y in zip(us, us[1:]):
        if x.end > y.start:
            raise ValueError(f"textos sobrepostos em {x.start:04x} e {y.start:04x}")
    return us


CLEARS = {0x10, 0x11, 0x12, 0x13, 0x15, 0x1F, 0x20, 0x54}   # comandos que começam caixa limpa


def follows(b, kind):
    """{comando 0F: [comandos 0F cujo texto ainda está na caixa quando ele começa]}."""
    ins = walk(b, kind)[0]
    out = {}
    for i in ins.values():
        todo, seen = [i.end] if i.op == 0x0F else [], set()
        while todo:
            j = ins.get(todo.pop())
            if j is None or j.pos in seen or j.op in CLEARS:
                continue
            seen.add(j.pos)
            if j.op == 0x0F:
                out.setdefault(j.pos, []).append(i.pos)
                continue
            todo += [j.end] if j.op not in STOP else []
            todo += [v for k, _, v in j.args if k == "p"]
    return out


def rebuild(b, kind, edits):
    """edits: {início: (fim, bytes novos)} -> roteiro novo, com todo ponteiro levado para o lugar novo."""
    out, p, moves = bytearray(), 0, []
    for s in sorted(edits):
        e, new = edits[s]
        out += b[p:s] + new
        p = e
        moves.append((s, e, len(new) - (e - s)))
    out += b[p:]

    def to(o):
        d = 0
        for s, e, k in moves:
            if o >= e:
                d += k
            elif o > s:
                raise ValueError(f"ponteiro para o meio do texto {s:04x}")
        return o + d

    for p, k in walk(b, kind)[1].items():
        v = u16(b, p)
        if v and v < len(b):   # 0 = nenhum; 0x8000 ou mais = tipo de movimento
            struct.pack_into("<H", out, to(p), to(v))
    return bytes(out)


CAST = ["ジュリオ", "クリス", "アルフ", "ローディ", "ルーレ", "モリスン", "グース", "シャーラ", "フィリー", "バダット", "ステラ",
        "ジョアンナ", "デュルゼル", "アルフレッド"]
