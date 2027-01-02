"""Regrava o texto do ED5 numa pasta de saída, só os arquivos que mudaram.
Uso: python -X utf8 -I tools/ed5/insert.py TEXTOS.json PASTA     {"id": "texto"}
     python -X utf8 -I tools/ed5/insert.py --check               provas: volta igual, texto maior volta igual, saltos no lugar e imagens
Também grava os PNGs de traducao/ed5/imagens.
"""
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from game import GAME, PACKS, ROOT, XP, Exe, campo, join, largura, lbdat, load_all, load_entry, pages, raw, show  # noqa: E402
import images  # noqa: E402
import imagens  # noqa: E402
import lote  # noqa: E402
from syntactic_wrap import has_orphan_eol, syntactic_wrap_words  # noqa: E402

MANIFEST = ROOT / "traducao" / "ed5" / "extracted" / "manifest.json"
WORK = 0x40000  # memória de leitura do motor, entrada comprimida (exe 0x42AD69)
# Memória do roteiro no exe: mapa até F000, batalha, sobra e biblioteca de 4000 num bloco só de 17000. Passam a 64 KB cada, o teto dos endereços u16.
# Depois, os textos de DT09 7 (itens e lojas) e 8 (magias), alocados à parte.
ROOM = {0x42ADAB: (0x17000, 0x34000), 0x47B206: (0xF000, 0x10000), 0x47B24B: (0x12000, 0x23000), 0x47B250: (0x13000, 0x24000),
        0x42AE78: (0xA000, 0x10000), 0x42AEA1: (0x4000, 0x10000)}
# Nome trocado no original (docs/ERROS_DO_ORIGINAL.md): {(entrada, posição do comando 12 ou 13): (antes, depois)}
FALANTE = {(325, 0x3436): (b"\x13\0", b"\x12\x0d"), (4, 0x7129): (b"\x13\0", b"\x12\x26"), (35, 0x4FFB): (b"\x13\0", b"\x13\1"),
           **{(145, p): (b"\x12\x22", b"\x12\x21") for p in (0x424, 0x437, 0x495, 0x4AC)}}
# Mesas de jogo: a caixa da fala abre no meio ou embaixo, longe da janela da escolha (visto no jogo)
LONGE = {150, 153, 154}
OLD_ROOM = {"mapa": 0xF000, "batalha": 0x3000, "lib": 0x4000, 7: 0xA000, 8: 0x4000}


def limit(pack, i, obj):
    return OLD_ROOM.get(obj.kind if pack != "ED5_DT09" else i)


def write_pack(old, new):
    """Pacote com entradas trocadas {número: dados}; o resto fica com os bytes de antes, inclusive o que sobra depois do bloco."""
    parts = lbdat.split(old)
    for i, d in new.items():
        parts[i] = lbdat.pack(d) + parts[i][lbdat.unpack(parts[i])[1]:]
        if len(parts[i]) > WORK:
            raise ValueError(f"entrada {i} com {len(parts[i])} bytes, o motor lê até {WORK}")
    return lbdat.join(old, parts)


def quebra(s, larg, col=0):
    """Põe {N} entre palavras onde a linha passa de `larg`; {N} que já veio fica. -> (texto, coluna em que parou)."""
    out = []
    for part in re.split(r"(\{(?:N|NEW|CLR)\})", s):
        if part in ("{N}", "{NEW}", "{CLR}"):
            col = 0
        elif col + largura(part) > larg:
            first_col = col
            words = part.split(" ")
            greedy_chunks = []
            cur_line_parts = []
            for i, w in enumerate(words):
                gap = " " * bool(i)
                if (i or col) and w and col + largura(gap + w) > larg:
                    greedy_chunks.append("".join(cur_line_parts))
                    cur_line_parts = []
                    gap, col = "", 0
                if largura(w) > larg:
                    raise ValueError(f"palavra maior que a linha de {larg} letras: {w!r}")
                cur_line_parts.append(gap + w)
                col += largura(gap + w)
            greedy_chunks.append("".join(cur_line_parts))
            if first_col == 0 and len(greedy_chunks) > 1 and not part.startswith(" "):
                dp_chunks = syntactic_wrap_words(words, larg, larg, largura, greedy_chunks)
                out.append("{N}".join(dp_chunks))
                col = largura(dp_chunks[-1])
            else:
                out.append("{N}".join(greedy_chunks))
            continue
        col += largura(part)
        out.append(part)
    return "".join(out), col


def recua(s, source, larg):
    """Repõe o recuo das linhas do original que começam com espaço (verso, assinatura, "continua"): o lote não deixa a tradução ter espaço ali.
    Recuo de 8 ou mais é centro ou direita: a linha nova fica centrada no mesmo ponto. Com número de linhas diferente, só a assinatura no fim."""
    old, new = source.split("{N}"), s.split("{N}")
    for i in range(1, len(old) + 1) if len(old) == len(new) else (1,) if len(new) > 1 else ():
        a, b = (re.sub(r"\{(?:C\w\w|NEW|CLR|S\d\d)\}", "", x[-i]) for x in (old, new))
        lead = largura(a) - largura(a.lstrip())
        if lead and b.strip() and b == b.lstrip() and (lead > 7 or len(old) == len(new)):
            pad = min(lead + (largura(a.strip()) - largura(b)) // 2 if lead > 7 else lead, larg - largura(b))
            new[-i] = re.sub(r"^((?:\{\w+\})*)", lambda m: m[1] + " " * max(pad, 0), new[-i])
    return "{N}".join(new)


def monta(s, source, larg, lines, col=0):
    """Tradução corrida -> texto da caixa. Repõe os {N} de enfeite do original (título, começo e fim) e quebra as linhas.
    Numa caixa de fala a linha a mais não precisa de comando: no {N} depois da última linha o motor espera o botão e abre outra página com o mesmo nome."""
    m = re.match(r"(?:\{NEW\})?\{C14\}[^{]*(\{N\}(?:\{C13\}|\{C15\})|\{C15\}\{N\})", source)
    t = m and re.match(r"((?:\{NEW\})?\{C14\}[^{]*?) *(?:\{N\})*(?:\{C13\}|\{C15\})(?:\{N\})* *", s)
    if t:
        s = t[1] + m[1] + s[t.end():]
    head, tail = (re.search(x, source)[0] for x in (r"^(\{N\})*", r"(\{N\})*$"))
    s = recua(s, source.removeprefix(head).removesuffix(tail), larg)
    # com a caixa cheia, a linha em branco do começo empurraria o fim para outra página, e a do fim abriria uma página vazia
    if head and not s.startswith("{N}") and re.split(r"\{NEW\}|\{CLR\}", quebra(head + s, larg)[0])[0].count("{N}") < (lines or 4):
        s = head + s
    if tail and not s.endswith("{N}") and quebra(s, larg, col)[0].count("{N}") < 2:
        s += tail
    return quebra(s, larg, col)


def seguidas(s):
    """{fala: [falas de antes que deixam a linha aberta]}: entre duas mensagens sem espera, sem nome e sem fechar, a 2ª continua onde a 1ª parou."""
    out = defaultdict(list)
    for p, op in s.ops.items():
        end = s.ends[p]
        # espera só no fim da mensagem: 02 também é argumento de comando (16 xx 02)
        todo, seen = [end] if op == 0x0F and s.d[end - 2] != 2 else [], set()
        while todo:
            q = todo.pop()
            c = s.ops.get(q)
            if q in seen or c in (None, 0x10, 0x11, 0x2B, 0x12, 0x13, 0x15, 0, 0x3B, 0x85):
                continue
            seen.add(q)
            if c == 0x0F:
                out[q + 1].append(p + 1)
                continue
            todo += [s.ends[q]] if c not in (2, 3) else []
            todo += [s.refs[r] for r in range(q + 1, s.ends[q]) if r in s.refs] if c in (1, 2, 3) else []
    return out


def cobertas(s, edits, nomeadas):
    """[(fala, letras que cabem, linhas da página que fica na tela)] em que a janela da escolha 3B, sempre no alto e no centro (0x47D9B0), cobre a fala.
    `edits` {posição: bytes} trocados; `nomeadas`: falas com nome na caixa, que têm uma linha a menos por página."""
    out = []
    for p, op in s.ops.items():
        todo, seen = [s.ends[p]] if op == 0x0F else [], set()
        while todo:
            q = todo.pop()
            c = s.ops.get(q)
            if q in seen or c in (None, 0, 0x0F, 0x10, 0x12, 0x13, 0x15, 0x2B):  # fecha a caixa ou começa outra fala
                continue
            seen.add(q)
            if c != 0x3B:
                todo += [s.ends[q]] if c not in (2, 3) else []
                todo += [s.refs[r] for r in range(q + 1, s.ends[q]) if r in s.refs]
                continue
            now = {t: show(*pages(edits.get(t, s.d[t:s.texts[t].end]))[-1]) for t in (p + 1, *range(q + 5, s.ends[q])) if t in s.texts}
            fala = re.split(r"\{(?:NEW|CLR)\}", now.pop(p + 1))[-1].split("{N}")
            n = 3 if p + 1 in nomeadas else 4
            # a janela começa em 32 + 8 x coluna e a fala em 120; 2 letras de folga, que a letra em alta resolução é mais larga
            cabem = (68 - max(map(largura, now.values()))) // 2 - 11 - 2
            page = fala[(len(fala) - 1) // n * n:]
            if max(map(largura, page)) > cabem:
                out.append((p + 1, cabem, page))
    return out


def apply(texts, objs, ids):
    """{id: texto} -> {(arquivo, entrada): {posição: bytes}}, só o que é diferente do original."""
    edits = defaultdict(lambda: defaultdict(dict))
    where = {tuple(at): i for i, places in ids.items() for at in places}
    before = {k: seguidas(o) for k, o in objs.items() if k[0] == "ED5_DT00"}

    def final(pack, i, p, page):
        """Texto da caixa -> (texto, coluna em que parou)."""
        obj, t = objs[pack, i], objs[pack, i].texts[p]
        old = pages(obj.d[p:t.end])
        now = show(*old[page])
        text = texts.get(where.get((pack, i, p, page)), now)
        col = 0
        if not page and p in before.get((pack, i), ()):
            antes = [final(pack, i, q, len(pages(obj.d[q:obj.texts[q].end])) - 1) for q in before[pack, i][p]]
            col = max(c for _, c in antes)
            word = re.sub(r"\{(?!N\}|NEW|CLR)\w+\}", "", text)
            if text != now and col and word[:1].isascii() and (word[:1].isalnum() or word[:1] in "\"'($-") and not word.startswith("'s") and any(not x.endswith(" ") for x, _ in antes):
                text = " " + text
        larg, lines, room = campo(pack, i, t.op, getattr(obj, "index", {}).get(p, 0))
        if text == now:
            return now, 0 if now.endswith("{N}") else col * ("{N}" not in now) + largura(now.split("{N}")[-1])
        if lines == 1:
            if "{N}" in text:
                raise ValueError("{N} não pode neste texto")
            if largura(text) > larg:
                raise ValueError(f"cabem {larg} letras: {text!r}")
            if room and len(raw(text)) > room:
                raise ValueError(f"{len(raw(text))} bytes, cabem {room}: {text!r}")
            return text, 0
        text, col = monta(text, now, larg, lines, col)
        if lines and text.count("{N}") >= lines:
            raise ValueError(f"cabem {lines} linhas de {larg} letras: {text!r}")
        return text, col

    for id_, text in texts.items():
        for pack, i, p, page in ids[id_]:
            obj = objs[pack, i]
            exe = isinstance(obj, Exe)
            now = obj.show(p) if exe else show(*pages(obj.d[p:obj.texts[p].end])[page])
            if text != now:
                try:
                    b = edits[pack, i][p][page] = obj.raw(obj.fit(p, text)) if exe else raw(final(pack, i, p, page)[0])
                    if exe and obj.name == XP and len(b) > obj.ROOM.get(p + obj.BASE, len(b)):
                        raise ValueError(f"{len(b)} bytes, cabem {obj.ROOM[p + obj.BASE]}: {text!r}")
                    if b"\2" in b and not exe:
                        raise ValueError("{02} separa páginas, não pode no texto")
                except (ValueError, UnicodeEncodeError) as x:
                    raise ValueError(f"{id_}: {x}") from None
    return {k: {p: join(objs[k].text(p) if isinstance(objs[k], Exe) else objs[k].d[p:objs[k].texts[p].end], pgs) for p, pgs in v.items()} for k, v in edits.items()}


def build(edits, objs):
    """-> {arquivo: bytes} dos que mudaram, {(arquivo, entrada): dados}."""
    done = {k: objs[k].build(v) for k, v in edits.items()}
    files = {}
    big = [k for k, d in done.items() if k[1] is not None and len(d) > (limit(*k, objs[k]) or 0xFFFF)]
    if big:
        exe = bytearray(done.get((XP, None), objs[XP, None].d))
        for p, (old, new) in ROOM.items():
            if struct.unpack_from("<I", exe, p - Exe.BASE)[0] != old:
                raise ValueError(f"exe diferente do esperado em {p:06x}")
            struct.pack_into("<I", exe, p - Exe.BASE, new)
        done[XP, None] = bytes(exe)
    for pack in PACKS:
        new = {i: d for (q, i), d in done.items() if q == pack}
        if new:
            files[f"{pack}.DAT"] = write_pack((GAME / f"{pack}.DAT").read_bytes(), new)
    files |= {q: d for (q, i), d in done.items() if i is None}
    return files, done, big


def check():
    objs, packs = load_all()
    man = json.loads(MANIFEST.read_text(encoding="utf-8"))
    ids = man["ids"]
    base = {i: r for f in (MANIFEST.parent / "scenes").glob("*.json") for r in json.loads(f.read_text(encoding="utf-8")) for i in [r["id"]]}
    assert base.keys() == ids.keys()
    # a) sem mudança: nada a trocar, e regravar tudo com os próprios bytes devolve os arquivos
    assert not apply({i: r["source"] for i, r in base.items()}, objs, ids)
    for pack in PACKS:
        old = (GAME / f"{pack}.DAT").read_bytes()
        assert write_pack(old, {}) == old and lbdat.split(old) == packs[pack], pack
        for (q, i), o in objs.items():
            if q == pack:
                assert o.build({p: o.d[p:t.end] for p, t in o.texts.items()}) == o.d, (q, i)
    for name in ("Ed5_xp.exe", "Ed5_cfg.exe"):
        o = objs[name, None]
        assert o.build({p: o.text(p) for p in o.texts}) == o.d == (GAME / name).read_bytes()
    print("a) texto original: todos os arquivos iguais byte a byte;", len(ids), "linhas")
    # b) inglês de teste no tamanho máximo de cada campo, relido com o mesmo extrator
    lim = json.loads((MANIFEST.parent.parent / "limites.json").read_text(encoding="utf-8"))
    sea = "The sea keeps its song, and the wind carries it home again. "

    def longer(i, r):
        note = dict(re.findall(r"(cat|max_bytes|caixa)=(\w+)", r["notes"]))
        room, box = note["max_bytes"], lim.get(note.get("caixa"))
        if "%" in r["source"] or "ページ番号" in r["source"] or re.search(r"\S\s{2,}\S", r["source"]) or room in ("2", "35"):
            return r["source"]
        if box and note["caixa"] != "loja":
            return (sea * 2)[:min(box[0], 60)].strip()
        if room != "livre":
            return sea[:int(room)].strip()
        if note["cat"] in ("item", "habilidade"):
            return "{C14}The name of a thing{C15}" + (sea * 2)[:90].strip()
        if note["cat"] in ("sistema", "ui", "batalha") and "file=Ed5" in r["notes"]:
            return r["source"] + " longer"
        return "".join(re.findall(r"\{(?!N\})\w+\}", r["source"])) + (sea * 9)[:12 + 2 * len(r["source"])].strip()
    test = {i: longer(i, r) for i, r in base.items()}
    edits = apply(test, objs, ids)
    for (pack, i), new in edits.items():
        for p, b in new.items() if pack == "ED5_DT00" else ():
            assert all(largura(x) <= 48 for x in re.split(r"\{N\}|\{02\}|\{NEW\}|\{CLR\}", show(b))) or objs[pack, i].texts[p].op != 0x0F, (pack, i, hex(p), show(b))
    files, done, big = build(edits, objs)
    n = refs = 0
    for (pack, i), d in done.items():
        o = objs[pack, i]
        if i is None:
            got = o.reread(d)
            for p, b in edits.get((pack, i), {}).items():
                assert got[p] == b, (pack, hex(p))
                n += 1
            continue
        again = load_entry(pack, i, d)
        a, b = sorted(o.texts), sorted(again.texts)
        assert len(a) == len(b), (pack, i)
        move = dict(zip(a, b))
        for p in edits[pack, i]:
            q = move[p]
            assert again.d[q:again.texts[q].end].rstrip() == edits[pack, i][p].rstrip() or i == 30, (pack, i, hex(p))  # rebuild põe um espaço quando um endereço cairia em 8000
            n += 1
        if hasattr(o, "ops"):
            x, y = sorted(o.ops), sorted(again.ops)
            assert [o.ops[v] for v in x] == [again.ops[v] for v in y], (pack, i)
            move |= dict(zip(x, y))
        if hasattr(o, "refs") and i != 30:
            u, v = sorted(o.refs), sorted(again.refs)
            assert len(u) == len(v)
            first = a[0] if a else len(o.d)
            for s, t in zip(u, v):
                old, new = o.refs[s], again.refs[t]
                # antes do primeiro texto nada anda; depois, tem de ser o mesmo comando ou texto
                assert (new == move[old]) if old in move else (new == old if old < first else not old), (pack, i, hex(s), hex(old), hex(new))
                refs += 1
    for pack in PACKS:
        fresh = lbdat.split(files[f"{pack}.DAT"])
        for i, e in enumerate(fresh):
            if (pack, i) in done:
                assert lbdat.unpack(e)[0] == done[pack, i]
            else:
                assert e == packs[pack][i], (pack, i)
    print(f"b) texto maior: {n} textos relidos iguais, {refs} endereços no mesmo comando ou texto; {len(big)} entradas passaram da memória original e pediram o aumento no exe")
    # c) quebra de linha e página
    words = (sea * 4).strip()
    t = monta(words, "あ{N}い", 48, None)[0]
    lines = t.split("{N}")
    assert len(lines) > 4 and max(map(largura, lines)) <= 48 and " ".join(lines) == words  # a 4ª linha com nome vira a página 2, no próprio motor
    assert not has_orphan_eol(lines)
    assert quebra("one two", 48, 43) == ("one{N}two", 3) and quebra("a{N}b", 48) == ("a{N}b", 1)
    assert monta("{C14}Sword{C15}Old.", "{C14}剣{N}{C15}古い。", 50, 4)[0] == "{C14}Sword{N}{C15}Old."
    assert monta("{NEW}{C14}Log{C13} One.", "{NEW}{C14}記録{N}{C13}一。", 48, None)[0] == "{NEW}{C14}Log{N}{C13}One."
    assert monta("The End", "{N}" + "\u3000" * 15 + "つづく", 48, None)[0] == "{N}" + " " * 29 + "The End"
    assert monta("{C13}To me!{N}To you!", "{C13}\u3000あ{N}\u3000い", 48, None)[0] == "{C13}  To me!{N}  To you!"
    assert monta("Bye.{N}Shao", "さよなら。{N}また。{N}" + "\u3000" * 18 + "シャオ", 48, None)[0] == "Bye.{N}" + " " * 37 + "Shao"
    assert monta("Old.", "{N}古い。", 48, None)[0] == "{N}Old." and not monta(words[:180], "{N}古い。", 48, None)[0].startswith("{N}")
    xp = objs[XP, None]
    assert xp.fit(0xBF6A8, "Auto-Move  On") == "Auto-Move     On    " and xp.fit(0xBF500, "{C14}Page{C15}") == "{C14}Page         {C15}"
    for p, s in ((0xBF6A8, "Auto-Move On"), (0xBF6A8, "Automatic Walking  On"), (0xBF62C, "Background Music")):
        try:
            xp.fit(p, s)
        except ValueError:
            continue
        raise AssertionError(s)
    assert seguidas(objs["ED5_DT00", 201])[10193] == [10180]  # "ヴォルフ。" e, depois de 16 08 02, o resto na mesma linha
    after = seguidas(objs["ED5_DT00", 330])
    assert len(after[0x65AD]) == 3 and after[0x658E] == after[0x6598] == after[0x65A7] != []  # um de três nomes, pela escolha por valor (03)
    print("c) quebra entre palavras, página, título, linha em branco e colunas do menu: certo")
    # d) a tradução de hoje: nada escondido debaixo da janela de escolha
    edits = apply(lote.Jogo("ed5").pronto, objs, ids)
    where = {tuple(at): i for i, places in ids.items() for at in places}
    ruins = []
    for (pack, i), o in objs.items():
        if pack == "ED5_DT00" and i not in LONGE:
            nomeadas = {p for (q, j, p, _), k in where.items() if (q, j) == (pack, i) and base[k].get("speaker")}
            for p, cabem, page in cobertas(o, edits.get((pack, i), {}), nomeadas):
                ruins.append(f"{where[pack, i, p, len(pages(o.d[p:o.texts[p].end])) - 1]}: cabem {cabem} letras antes da janela de escolha: {page}")
    if ruins:
        raise SystemExit("\n".join(ruins))
    print("d) escolha 3B: nenhuma linha da fala passa do começo da janela")


def main():
    if sys.argv[1:] == ["--check"]:
        check()
        images.confere_lote()
        for f in sorted((imagens.ROOT / "traducao/ed5/imagens").glob("ED5_DT09_003?.png")):   # resumo de capítulo: o jogo recorta uma linha a cada 20 pontos
            tinta = imagens.le(f, 3).max((1, 2)) > 30
            assert not tinta[20:221:20].any(), f"{f.name}: linha passa da faixa"
        return imagens.confere(images, "ed5")
    texts, out = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8")), Path(sys.argv[2]).resolve()
    if out == GAME.resolve() or GAME.resolve() in out.parents:
        raise SystemExit("a saída não pode ser a cópia do jogo")
    objs, _ = load_all()
    ids = json.loads(MANIFEST.read_text(encoding="utf-8"))["ids"]
    edits = apply(texts, objs, ids)
    for (i, p), (old, new) in FALANTE.items():
        s = objs["ED5_DT00", i]
        assert s.ops[p] == old[0] and s.d[p:p + 2] == old, (i, hex(p))
        s.patch[p] = new
        edits.setdefault(("ED5_DT00", i), {})
    files, _, big = build(edits, objs)
    out.mkdir(parents=True, exist_ok=True)
    for name, d in files.items():
        (out / name).write_bytes(d)
        print(name, len(d))
    imagens.grava(images, "ed5", out, list(files))
    images.deitados(out)
    if big:
        print("memória do roteiro aumentada no exe por causa de:", *(f"{p}/{i}" for p, i in big))


if __name__ == "__main__":
    main()
