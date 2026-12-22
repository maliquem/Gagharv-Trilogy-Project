"""Roteiro do ED5 (ED5_DT00 e ED5_DT03): desmonta, acha os textos e regrava com tamanho novo.
Tamanhos lidos dos tratadores do exe: tabela 0x4C0278, um ponteiro por comando. Tudo que é endereço é u16 desde o início da entrada.
"""
import struct
from bisect import bisect_left
from collections import namedtuple

# E = expressão, T = um termo de expressão, A = endereço, S = texto até 00, L = opções (01 separa, 00 fim), W = seletor, número = bytes
OPS = {0: "", 1: "EA", 2: "A", 3: "W", 4: "E", 5: "2E", 6: "2", 7: "A", 8: "T", 9: "", 0x0A: "T", 0x0B: "T", 0x0C: "", 0x0D: "",
       0x0E: "A", 0x0F: "S", 0x10: "", 0x11: "", 0x12: "1", 0x13: "1", 0x14: "5", 0x15: "S", 0x16: "2", 0x17: "1", 0x18: "2",
       0x19: "2", 0x1A: "", 0x1B: "2", 0x1C: "", 0x1D: "2", 0x1E: "1", 0x1F: "2", 0x20: "1", 0x21: "A", 0x22: "2", 0x23: "3",
       0x24: "5", 0x25: "5", 0x26: "1", 0x27: "5", 0x28: "", 0x29: "", 0x2A: "", 0x2B: "", 0x2C: "2", 0x2D: "", 0x2E: "4",
       0x2F: "7", 0x30: "T3", 0x31: "", 0x32: "1", 0x33: "2", 0x34: "2", 0x35: "2", 0x36: "T", 0x37: "1", 0x38: "3", 0x39: "1",
       0x3A: "", 0x3B: "4L", 0x3C: "2", 0x3D: "2", 0x3E: "1", 0x3F: "2", 0x40: "2", 0x41: "2", 0x42: "4", 0x43: "2", 0x44: "2",
       0x45: "", 0x46: "2", 0x47: "", 0x48: "1", 0x49: "9", 0x4A: "", 0x4B: "1", 0x4C: "36", 0x4D: "2", 0x4E: "2", 0x4F: "",
       0x50: "1", 0x51: "3", 0x52: "2", 0x53: "2", 0x54: "Z", 0x55: "Z", 0x56: "", 0x57: "1", 0x58: "", 0x59: "1", 0x5A: "1",
       0x5B: "TT3", 0x5C: "1EE", 0x5D: "1EE", 0x5E: "2", 0x5F: "2", 0x60: "2", 0x61: "2", 0x62: "", 0x63: "8", 0x64: "4",
       0x65: "6", 0x66: "1", 0x67: "2", 0x68: "2", 0x69: "3", 0x6A: "", 0x6B: "2E", 0x6C: "", 0x6D: "", 0x6E: "2E", 0x6F: "L",
       0x70: "1", 0x71: "5", 0x72: "1", 0x73: "2", 0x74: "3", 0x75: "6", 0x76: "1", 0x77: "5", 0x78: "", 0x79: "3", 0x7A: "3",
       0x7B: "1", 0x7C: "1", 0x7D: "2", 0x7E: "4", 0x7F: "2", 0x80: "2", 0x81: "", 0x82: "3", 0x83: "1", 0x84: "2", 0x85: "4L",
       0x86: "9", 0x87: "", 0x88: "5", 0x89: "3", 0x8A: "1", 0x8B: "1", 0x8C: "", 0x8D: "2", 0x8E: "2", 0x8F: "",
       0x90: "1A1", 0x91: "A", 0x92: "1", 0x93: "3", 0x94: "A", 0x97: "4", 0x98: "2", 0x99: "1", 0x9A: "5"}
END = {0, 2, 3}
NONE = 0x8000  # nas tabelas de personagens: sem rotina
Text = namedtuple("Text", "pos end op")  # bytes do texto, sem o 00 final; op = comando que o mostra


def rebuild(data, texts, refs, new):
    """Troca textos ({posição: bytes}) e corrige cada endereço u16 {onde: alvo}. Alvo 0 = nenhum."""
    cuts, out, p, shift = [], bytearray(), 0, 0
    for a in sorted(new):
        e = texts[a].end
        out += data[p:a] + new[a]
        p, shift = e, shift + len(new[a]) - (e - a)
        cuts.append((a, e, shift))
    out += data[p:]
    starts = [c[0] for c in cuts]

    def at(x):
        i = bisect_left(starts, x) - 1  # texto que começa em x não se desloca por ele mesmo
        if i < 0:
            return x
        if x < cuts[i][1]:
            raise ValueError(f"endereço {x:04x} no meio de um texto trocado")
        return x + cuts[i][2]

    for w, t in refs.items():
        if t:
            if at(t) > 0xFFFF:
                raise ValueError("entrada passa de 64 KB")
            if at(t) == NONE:  # o motor leria "sem rotina": um espaço no fim do último texto trocado antes dele resolve
                a = starts[bisect_left(starts, t) - 1]
                return rebuild(data, texts, refs, {**new, a: new[a] + b" "})
            struct.pack_into("<H", out, at(w), at(t))
    return bytes(out)


def wide(b):
    """Largura de uma opção de escolha; script.py não conhece as etiquetas de game.py."""
    from game import largura, show
    return largura(show(b))


class Script:
    def __init__(self, data):
        self.d, self.cover, self.ops = data, bytearray(len(data)), {}
        self.ends, self.patch = {}, {}  # patch: {posição: bytes} de comando trocado sem mudar de tamanho
        self.refs, self.texts, self.todo = {}, {}, []

    def build(self, new):
        d = bytearray(self.d)
        for p, b in self.patch.items():
            d[p:p + len(b)] = b
        for p, op in self.ops.items():
            if op in (0x3B, 0x85):  # o 2º número do comando é a largura do menu de escolha, com 2 de margem
                opts = [q for q in range(p + 5, self.ends[p]) if q in self.texts]
                if any(q in new and new[q] != self.d[q:self.texts[q].end] for q in opts):
                    d[p + 2] = max(wide(new.get(q, self.d[q:self.texts[q].end])) for q in opts) + 2
        return rebuild(bytes(d), self.texts, self.refs, new)

    def u16(self, p):
        return struct.unpack_from("<H", self.d, p)[0]

    def ref(self, p, code=False):
        t = self.refs[p] = self.u16(p)
        if t > len(self.d):
            raise ValueError(f"endereço {t:04x} fora da entrada, em {p:04x}")
        if code and t:  # 0 = nenhum
            self.todo.append(t)
        return t

    def mark(self, a, b, kind):
        if b > len(self.d) or any(k not in (0, kind) for k in self.cover[a:b]):
            raise ValueError(f"trecho {a:04x}-{b:04x} já usado ou fora")
        self.cover[a:b] = bytes([kind]) * (b - a)

    def expr(self, p, one=False):
        while True:
            c = self.d[p]
            p += 3 if c & 0x80 else 1
            if one:
                return p
            if c == 0x7B:  # comando chamado de dentro da conta
                p = self.op(p, True)
            elif c == 0x60 or 0x72 <= c <= 0x7A:  # fim, ou guarda na memória: encerra a conta
                return p

    def string(self, p, op, many):
        while True:
            q = p
            while (c := self.d[q]) and not (many and c == 1):
                q += 2 if 0x81 <= c < 0xA0 or c >= 0xE0 else 1
            self.texts[p] = Text(p, q, op)
            p = q + 1
            if not c:
                return p

    def op(self, p, inner=False):
        start, op = p, self.d[p]
        p += 1
        for k in filter(None, OPS[op].replace("36", "$")):
            if k == "E" or k == "T":
                p = self.expr(p, k == "T")
            elif k == "A":
                self.ref(p, op < 0x90)
                p += 2
            elif k == "W":
                p = self.expr(p)
                n = self.u16(p)
                p += 2
                for i in range(n):
                    self.ref(p + 4 * i + 2, True)
                p += 4 * n + 2
                self.ref(p - 2, True)
            elif k in "SL":
                p = self.string(p, op, k == "L")
            elif k == "Z":
                p += 1 if self.d[p] else 2
            else:
                p += 36 if k == "$" else int(k)
        self.ops[start], self.ends[start] = op, p
        if not inner:
            self.mark(start, p, 1)
        return p

    def run(self, p=None):
        if p is not None:
            self.todo.append(p)
        while self.todo:
            p = self.todo.pop()
            while self.ops.get(p) is None or not self.cover[p]:
                if self.cover[p]:
                    raise ValueError(f"salto para o meio de outro trecho: {p:04x}")
                op = self.d[p]
                q = self.op(p)
                if op in END:
                    break
                p = q

    def name(self, p, op):
        if p not in self.texts:
            q = self.d.index(0, p)
            self.texts[p] = Text(p, q, op)
            self.mark(p, q + 1, 3)
        return self.texts[p].end + 1

    def names(self, n):
        """n textos seguidos a partir da posição do cabeçalho 0x1E: 0 é o nome do mapa, i+1 é quem fala com `12 i`."""
        p = self.u16(0x1E)
        for _ in range(n):
            p = self.name(p, 0x12)

    def rest(self):
        """Comandos que ninguém chama: em sequência, para achar texto e endereço deles também."""
        p = 0
        while p < len(self.d):
            if self.cover[p]:
                p += 1
                continue
            while p < len(self.d) and not self.cover[p]:
                p = self.op(p)
            self.run()


def load_map(d):
    s = Script(d)
    n, w = s.u16(0x12), {o: s.u16(o) for o in range(0, 0x20, 2)}
    tables = [(w[0x10], 18 * n), (w[0x14], 2 * n), (w[0x16], 2 * n), (w[0x18], 18 * s.u16(0x1A))]
    for o in (6, 0xA, 0xC, 0xE):
        s.ref(o, True)
    for o in (0x10, 0x14, 0x16, 0x18, 0x1E):
        s.ref(o)
    p, end = 0x20, min(t for t, _ in tables)
    while p < end:
        s.ref(p + 0x1C)
        s.ref(p + 0x1E)
        end = min(end, s.refs[p + 0x1C], s.refs[p + 0x1E])
        p += 32
    if p != end:
        raise ValueError("ligações de mapa fora do padrão")
    for t in (w[0x14], w[0x16]):
        for q in range(t, t + 2 * n, 2):
            if s.u16(q) != NONE:
                s.ref(q, True)
    for q in range(w[0x18], w[0x18] + 18 * w[0x1A], 18):
        s.ref(q + 16, True)
    s.mark(0, w[0x16] + 2 * n, 2)
    s.names(n + 1)
    s.run()
    return s


def load_lib(d):
    s = Script(d)
    s.run(0)
    return s


def load_battle(d):
    s = Script(d)
    t = s.ref(6)
    p, end = t, len(d)
    while p < end:  # nomes dos inimigos: ponteiros até o primeiro nome
        end = min(end, s.ref(p))
        s.name(s.refs[p], 0x90)
        p += 2
    s.ref(8)
    s.ref(2, True)
    s.ref(4, True)
    s.run()
    for p, a in list(s.refs.items()):
        if d[p - 1] == 0x94 and s.ops.get(p - 1) == 0x94:
            s.name(a, 0x94)
    return s


KIND = {"mapa": load_map, "lib": load_lib, "batalha": load_battle}
