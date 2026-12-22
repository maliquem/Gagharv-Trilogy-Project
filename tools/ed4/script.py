"""Máquina de roteiro do ED4: lê cada instrução, acha todos os ponteiros e troca textos de tamanho.
Tabela de comandos do exe em 0x4DB130 (144 comandos), avaliador de expressões em 0x468A80 e 0x468F00.
Uso: python -X utf8 -I tools/ed4/script.py ARQ.bin   lista as instruções
"""
import sys
from bisect import bisect_left
from pathlib import Path

# B u8, H u16, I u32, P ponteiro u16 (relativo ao começo do arquivo), E expressão, S texto até NUL,
# L textos até um vazio, W lista de u16 até 0xFFFF, T tabela do switch; número = bytes crus
ARGS = """
00: 01:EP 02:P 03:ET 04:P 05:B 06:B 07:B 08:B 09:H 0a:HHBB 0b: 0c:HHHH 0d: 0e:HIIII 0f:B
10: 11:HBP 12:HB 13:HB 14:HBH 15:HBHIIIIIIII 16:P 17:BH 18:BHB 19:B 1a:H 1b:BB 1c:BB 1d:B 1e:HHHHHL 1f:
20:HHHHHHHHHHHHHHH 21:H 22:H 23:I 24:H 25:H 26:H 27:H 28: 29:H 2a: 2b:HBB 2c:B 2d:H 2e:HH 2f:HH
30: 31: 32: 33:H 34:H 35:B 36:BE 37:H 38:HE 39:H 3a:HE 3b:HB 3c:HBE 3d:HBB 3e:I 3f:H
40:HE 41:H 42: 43: 44:S 45: 46: 47: 48: 49:S 4a:H 4b:HH 4c: 4d:HHHH 4e:HHHHHHB 4f:HHHHHHB
50:H 51: 52: 53: 54: 55:HH 56:HH 57:HP 58:HP 59:H 5a:HHH 5b:HH 5c:H 5d:HB 5e:H 5f:HHHH
60:HH 61:HH 62:HBHH 63:H 64:H 65:HH 66:H 67:HHHHHHH 68:HHHHHHHHHH 69:HHHHHH 6a:W 6b:H 6c:HBIIII 6d:HH 6e:BHHHHHHH 6f:BH
70:H 71: 72:HH 73:HHHH 74:S 75: 76:HHIIIIIIII 77: 78:BBBB 79:H 7a:H 7b:HHH 7c:BBB 7d:B 7e:HHH 7f:H
80: 81:HHHHH 82:BBBBB 83:HHB 84:HH 85:S 86:BB 87:HH 88: 89:P 8a: 8b: 8c:H 8d:HB 8e:B 8f:
"""
ARGS = {int(k, 16): v for k, v in (x.split(":") for x in ARGS.split())}
SIZE = {"B": 1, "H": 2, "I": 4}
OPS = dict(zip(range(0x61, 0x7D), "== != < > <= >= ! && & | + - neg ^ * / % = *= /= %= += -= &= ^= |= {} ~".split()))
STOPS = {0x00, 0x02, 0x03}  # sem instrução seguinte


class Bad(ValueError):
    pass


def u16(d, p):
    return d[p] | d[p + 1] << 8


class Ins:
    """at, end, op, args; refs = [(posição, alvo)]; texts = [(início, fim)] sem o NUL."""

    def __init__(self, d, p):
        self.at, self.op, self.args, self.refs, self.texts = p, d[p], [], [], []
        self.end = self._body(d, p)

    def _body(self, d, p, inner=False):
        op = d[p]
        if op not in ARGS:
            raise Bad(f"comando {op:02x} em {p:#x}")
        p += 1
        self.args.append(f"c{op:02x}" if inner else op)
        for a in ARGS[op]:
            if a in SIZE:
                self.args.append(int.from_bytes(d[p:p + SIZE[a]], "little"))
                p += SIZE[a]
            elif a == "P":
                p = self._ref(d, p)
            elif a == "E":
                p = self._expr(d, p)
            elif a == "S":
                p = self._text(d, p)
            elif a == "L":
                while d[p]:
                    p = self._text(d, p)
                p += 1
            elif a == "W":
                while u16(d, p) != 0xFFFF:
                    self.args.append(u16(d, p))
                    p += 2
                p += 2
            else:
                n = u16(d, p)
                p += 2
                for _ in range(n):
                    self.args.append(u16(d, p))
                    p = self._ref(d, p + 2)
                p = self._ref(d, p)
        if p > len(d):
            raise Bad(f"passou do fim em {self.at:#x}")
        return p

    def _ref(self, d, p):
        self.refs.append((p, u16(d, p)))
        self.args.append(f"->{u16(d, p):x}")
        return p + 2

    def _text(self, d, p):
        e = d.index(0, p)
        self.texts.append((p, e))
        self.args.append(d[p:e].decode("cp932", "replace"))
        return e + 1

    def _expr(self, d, p):
        while True:
            c = d[p]
            p += 1
            if c == 0:
                self.args.append(int.from_bytes(d[p:p + 4], "little", signed=True))
                p += 4
            elif c == 0x7B:
                p = self._body(d, p, True)
            elif 0x60 < c < 0x7D:
                self.args.append(OPS[c])
                if 0x72 <= c <= 0x7A:
                    return p
            elif c == 0x60:
                return p
            else:
                raise Bad(f"expressão {c:02x} em {p - 1:#x}")


def walk(d, starts, end):
    """Segue o roteiro a partir das entradas -> {posição: Ins}."""
    seen, todo = {}, list(starts)
    while todo:
        p = todo.pop()
        while p not in seen:
            if not 0 < p < end:
                raise Bad(f"alvo {p:#x} fora do roteiro")
            i = seen[p] = Ins(d, p)
            todo += [t for _, t in i.refs if t or i.op != 0x89]
            if i.op in STOPS:
                break
            p = i.end
    return seen


def header(d):
    """Cena (pacote SCENARIO) -> (refs do cabeçalho [(posição, alvo)], entradas de roteiro {alvo: de onde}, fim do roteiro)."""
    refs, starts = [], {}

    def ptr(p, who=None):
        t = u16(d, p)
        refs.append((p, t))
        if who and t:
            starts.setdefault(t, who)
        return t

    actors, events, names, exits = ptr(0x0E), ptr(0x12), ptr(0x16), ptr(0x18)
    n = 0
    while 0x1C + 26 * n < min(actors, u16(d, 0x1C + 0x10)):
        p = 0x1C + 26 * n
        ptr(p + 0x10)
        ptr(p + 0x12)
        ptr(p + 0x14, f"parte {n} entrada")
        ptr(p + 0x16, f"parte {n} início")
        ptr(p + 0x18, f"parte {n} jogador")
        n += 1
    for k in range(u16(d, 0x10) - 1):
        ptr(actors + 16 * k + 12, f"ator {k + 1} movimento")
        ptr(actors + 16 * k + 14, f"ator {k + 1} conversa")
    for k in range(u16(d, 0x14)):
        ptr(events + 14 * k + 12, f"evento {k}")
    for k in range(u16(d, 0x1A)):
        ptr(exits + 8 * k + 6, f"saída {k}")
    return refs, starts, names


def linear(d, p, end):
    """Todas as instruções de p até end, na ordem do arquivo, com as que nenhum salto alcança."""
    out = []
    while p < end:
        out.append(Ins(d, p))
        p = out[-1].end
    if p != end:
        raise Bad(f"última instrução passa de {end:#x}")
    return out


def relink(d, refs, edits):
    """Troca os trechos [(início, fim, bytes)] e refaz os ponteiros -> (dados, função posição velha -> nova)."""
    edits = sorted(edits)
    starts, shift, out, p = [e[0] for e in edits], [0], bytearray(), 0
    for a, b, new in edits:
        if a < p:
            raise Bad(f"trocas sobrepostas em {a:#x}")
        out += d[p:a] + new
        shift.append(shift[-1] + len(new) - (b - a))
        p = b
    out += d[p:]

    def at(q):
        k = bisect_left(starts, q)
        if k and edits[k - 1][1] > q:
            raise Bad(f"ponteiro para o meio de um trecho trocado: {q:#x}")
        return q + shift[k]

    for pos, target in refs:
        t = at(target)
        if t > 0xFFFF:
            raise Bad(f"alvo {t:#x} não cabe em 16 bits")
        q = at(pos)
        out[q:q + 2] = t.to_bytes(2, "little")
    return bytes(out), at


if __name__ == "__main__":
    data = Path(sys.argv[1]).read_bytes()
    _, begin, stop = header(data)
    for at, ins in sorted(walk(data, begin, stop).items()):
        if at in begin:
            print(f"--- {begin[at]}")
        print(f"{at:04x} {ins.args[0]:02x}", *ins.args[1:])
