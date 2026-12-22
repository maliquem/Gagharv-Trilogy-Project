"""Extrai todo o texto do ED3 para traducao/ed3/extracted (formato gametrans).
Uso: python -X utf8 -I tools/ed3/extract.py [PASTA_DO_JOGO [PASTA_DE_SAÍDA]]
"""
import json
import re
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ed3fmt as F  # noqa: E402

LIMIT = 40
# (primeiro endereço, categoria, cena, maior tamanho seguro em bytes, caixa em colunas e linhas); None = livre
EXE_PARTS = [
    (0x4521D0, "batalha", "x_batalha", None, (14, 2)), (0x4521E0, "batalha", "x_batalha", None, (18, 2)),
    (0x452384, "batalha", "x_batalha", 18, (18, 1)),
    (0x452494, "ui", "x_menu", None, (48, 4)), (0x45263C, "ui", "x_menu", None, (8, 1)), (0x452664, "ui", "x_menu", None, (14, 1)),
    (0x4526C4, "ui", "x_menu", None, (8, 1)), (0x452730, "ui", "x_menu", None, (6, 1)), (0x452768, "ui", "x_menu", None, (8, 1)),
    (0x4527EC, "ui", "x_menu", None, (22, 2)), (0x45280C, "ui", "x_menu", None, (6, 1)), (0x45283C, "ui", "x_menu", None, (32, 2)),
    (0x4528F8, "ui", "x_menu", None, (10, 1)), (0x452910, "ui", "x_menu", 20, (19, 1)), (0x452958, "ui", "x_menu", None, (10, 1)),
    (0x452970, "ui", "x_menu", None, (8, 1)), (0x4529A0, "ui", "x_menu", None, (16, 1)), (0x452A04, "sistema", "x_sistema", None, None),
    (0x4533C4, "mapa", "x_paises", None, (12, 1)), (0x453424, "missao", "x_capitulos", None, (12, 2)),
    (0x45352C, "habilidade", "x_magias", 16, (16, 1)), (0x453678, "nome", "x_nomes", 12, (12, 1)),
    (0x454940, "sistema", "x_sistema", None, None), (0x456320, "item", "x_itens", 19, (16, 1)),
    (0x456980, "ui", "x_status", None, (14, 1)), (0x4569F4, "ui", "x_status", None, (16, 1)), (0x456A80, "ui", "x_status", None, (10, 1)),
    (0x456AC8, "ui", "x_status", 17, (16, 1)), (0x45701C, "ui", "x_status", 21, (13, 1)), (0x45706C, "ui", "x_status", 6, (6, 1)),
    (0x457994, "ui", "x_status", None, (20, 1)), (0x4579C4, "ui", "x_menu", None, (20, 1)), (0x457A00, "sistema", "x_sistema", None, None),
    (0x4583FC, "ui", "x_menu", 15, (11, 1)), (0x458DF8, "sistema", "x_sistema", None, None),
    (0x458FB4, "sistema", "x_sistema", None, (32, 1)), (0x459064, "sistema", "x_sistema", None, (30, 2)),
    (0x459338, "ui", "x_menu", None, (6, 1)), (0x45946C, "ui", "x_menu", None, (8, 1)),
]
# nomes de país só em kana estreito: entram no fim da cena, para os ids antigos não mudarem
LATE = {0x4533D4, 0x453404, 0x453410, 0x45341C}
# formatos com folga maior que o original: 0x4569C4 a 0x456A88 vão para a descrição, que o insert.py aumenta
FORMAT = {0x4569C4: 12, 0x4569D4: 12, 0x4569DC: 30, 0x456A88: 40}
EXE_OUT = {0x454808: "nome da fonte do Windows", 0x45487C: "letras que o motor desenha antes, para o cache",
           0x45841C: "tabela de katakana meia largura", 0x458498: "tabela de hiragana meia largura"}
# o que o tools/lote.py usa quando a nota não traz caixa=; fala, cena e livro não têm teto: o insert.py abre outra página
CAT_BOX = {"nome": (45, 1), "monstro": (16, 1), "mapa": (12, 2), "item": (16, 1), "habilidade": (16, 1), "missao": (12, 2)}
GLOBAL = {"nome": "y_nomes", "monstro": "y_monstros", "mapa": "y_mapas"}


def category(fid, kind, u):
    if u.what in ("grupo", "inimigo"):
        return "monstro"
    if u.what in ("nome", "mapa"):
        return u.what
    if u.what == "rotulo":
        return "mapa"
    if u.what == "descricao":
        return "habilidade"
    if kind == "mapa":
        return "ui" if u.what == "opcao" else "cutscene" if u.group.startswith(("evento", "gatilho")) else "dialogo"
    if kind == "batalha" or 0xC006 <= fid < 0xC014:
        return "batalha"
    if u.what == "opcao":
        return "ui"
    if 0xC067 <= fid < 0xC06F:
        return "livro"
    return ("item" if u.start < 0x63D else "habilidade") if fid == 0xC004 else "dialogo"


def max_bytes(u, cat):
    """Limites lidos do executável; None = livre."""
    if u.what == "mapa":
        return 15   # título do save: 16 bytes em 0x4C4CEC, só até a primeira quebra
    if cat == "monstro":
        return 16   # aviso "A, B e C apareceram": 64 bytes em 0x464788
    if u.what == "opcao":
        return {0x3B: 99, 0x57: 29, 0x63: 19, 0x5C: 7}.get(u.op)
    return 45 if u.what == "nome" else None   # nome de quem fala: 48 bytes na caixa, com cor antes e depois


def box(fid, u):
    """(colunas, linhas) do lugar onde o texto aparece; None = caixa de fala, que continua em outra página."""
    if u.what == "opcao":
        return {0x3B: (40, 1), 0x57: (29, 1), 0x63: (18, 1), 0x5C: (6, 1)}[u.op]
    if fid == 0xC004 or u.what == "descricao":
        return 48, 1 if u.text.startswith("{x18}") and u.text.endswith("{N}") else 3   # 4 linhas: o nome e mais 3
    return {"mapa": (12, 2), "rotulo": (24, 1), "grupo": (16, 1), "inimigo": (16, 1), "nome": (45, 1)}.get(u.what)


def collect(game):
    """-> [(arquivo, entrada, posição, fim, cat, texto, falante, máximo, contexto, cena, grupo, condição, caixa)]."""
    rows = []
    for k in [*range(9), 12]:
        path = F.pack_path(game, k)
        for n, e in enumerate(F.lbdat.read(path)):
            if not e:
                continue
            fid = k << 12 | n
            b = F.lbdat.unpack(e)[0]
            kind = F.kind_of(b, fid)
            if not kind:
                continue
            us = F.units(b, kind)
            place = next((re.sub(r"\{N\}\s*", "/", u.text).strip("/ 　") for u in us if u.what == "mapa"), "")
            order = {name: i for i, (_, name) in enumerate(F.entry_points(b, kind))}
            for u in sorted(us, key=lambda u: (order.get(u.group, 999), u.start)):
                cat = category(fid, kind, u)
                part = {"mapa": "np", "batalha": "bt"}.get(kind, "tx")
                if u.group.startswith(("evento", "gatilho")):
                    part = "ev"
                scene = GLOBAL.get(cat) or (f"c{k}_{n:03}_{part}" if k < 9 else f"w_{n:03}_{part}")
                ctx = [f"mapa={place}"] if place and u.what != "mapa" else []
                if u.group:
                    ctx.append(u.group)
                if u.cond:
                    ctx.append("se " + " e ".join(c.replace("!!", "") for c in u.cond[-3:]))
                rows.append((path.name, n, u.start, u.end, cat, u.text, u.speaker, max_bytes(u, cat), ctx, scene, u.group, u.cond, box(fid, u)))
    b = (Path(game) / "Ed3_win.exe").read_bytes()
    for a, s, _ in sorted(F.exe_strings(b), key=lambda x: x[0] in LATE):
        if a in EXE_OUT:
            continue
        _, cat, scene, limit, size = [p for p in EXE_PARTS if p[0] <= a][-1]
        ctx = [f"colunas={len(s)}"] + (["formato: manter os % na mesma ordem"] if b"%" in s else [])
        if b"%" in s:
            limit = FORMAT.get(a, len(s))
            size = limit, 1
        rows.append(("Ed3_win.exe", 0, a, a + len(s), cat, F.to_text(s)[0], "", limit, ctx, scene, "", (), size))
    return rows


def build(rows):
    """-> (cenas {nome: [linhas]}, manifesto {id: dados}). Fora de diálogo, texto igual vira uma linha só."""
    lines, first = {}, {}
    for r in rows:
        file, n, a, z, cat, text, who, limit, ctx, scene, group, cond, size = r
        key = (cat, text)
        if cat not in ("dialogo", "cutscene"):
            if key in first:
                m = first[key]
                m["places"].append([file, n, a, z])
                m["max"] = min((x for x in (m["max"], limit) if x is not None), default=None)
                m["box"] = min((x for x in (m["box"], size) if x), default=None)
                continue
        m = {"places": [[file, n, a, z]], "max": limit, "cat": cat, "text": text, "who": who, "ctx": ctx, "box": size, "group": group, "cond": cond}
        first.setdefault(key, m)
        if first[key] is not m:
            m["same"] = first[key]
        lines.setdefault(scene, []).append(m)
    scenes = {}
    for scene, ms in lines.items():
        parts, cur = [], []
        groups = []
        for m in ms:
            if groups and groups[-1][-1]["group"] == m["group"]:
                groups[-1].append(m)
            else:
                groups.append([m])
        for g in groups:
            while len(g) > LIMIT:   # conversa grande: corta onde a condição muda, de preferência perto do limite
                cuts = [i for i in range(LIMIT // 2, LIMIT + 1) if g[i]["cond"] != g[i - 1]["cond"]]
                i = cuts[-1] if cuts else LIMIT
                parts += [cur] if cur else []
                parts.append(g[:i])
                cur, g = [], g[i:]
            if len(cur) + len(g) > LIMIT:
                parts.append(cur)
                cur = []
            cur = cur + g
        parts += [cur] if cur else []
        for i, p in enumerate(parts):
            scenes[scene if len(parts) == 1 else f"{scene}{i + 1:02}"] = p
    for name, ms in scenes.items():
        for i, m in enumerate(ms):
            m["id"] = f"{name}_{i + 1:03}"
    out, manifest = {}, {}
    for name, ms in scenes.items():
        out[name] = []
        for m in ms:
            file, n, a, _ = m["places"][0]
            notes = [f"file={file}#{n}@{a:04X}", f"cat={m['cat']}", f"max_bytes={m['max'] or 'livre'}", *m["ctx"]]
            if m["box"] and m["box"] != CAT_BOX.get(m["cat"]):
                notes.append("caixa=c{}x{}".format(*m["box"]))
            if len(m["places"]) > 1:
                notes.append(f"usado em {len(m['places'])} lugares")
            if "same" in m:
                notes.append(f"igual a {m['same']['id']}")
            out[name].append({"id": m["id"], "source": m["text"], **({"speaker": m["who"]} if m["who"] else {}), "notes": " | ".join(notes)})
            manifest[m["id"]] = {"cat": m["cat"], "max_bytes": m["max"], "box": m["box"], "places": m["places"]}
    return out, manifest


def extract(game=F.GAME):
    return build(collect(game))


if __name__ == "__main__":
    game = Path(sys.argv[1]) if len(sys.argv) > 1 else F.GAME
    dst = Path(sys.argv[2]) if len(sys.argv) > 2 else F.OUT
    scenes, manifest = extract(game)
    (dst / "scenes").mkdir(parents=True, exist_ok=True)
    for old in (dst / "scenes").glob("*.json"):
        if old.stem not in scenes:
            old.unlink()
    for name, ls in scenes.items():
        (dst / "scenes" / f"{name}.json").write_text(json.dumps(ls, ensure_ascii=False, indent=1), "utf-8")
    counts = Counter(m["cat"] for m in manifest.values())
    info = {"jogo": "ed3", "contagem": counts, "cenas": len(scenes), "linhas": len(manifest),
            "fora": {f"{a:06X}": r for a, r in EXE_OUT.items()}, "lines": manifest}
    (dst / "manifest.json").write_text(json.dumps(info, ensure_ascii=False, indent=None, separators=(",", ":")), "utf-8")
    if len(sys.argv) < 3:
        boxes = {"c{}x{}".format(*m["box"]): m["box"] for m in manifest.values() if m["box"]}
        limits = {**dict.fromkeys(["dialogo", "cutscene", "livro", "batalha", "ui", "sistema"]), **CAT_BOX, **dict(sorted(boxes.items()))}
        (F.OUT.parent / "limites.json").write_text(json.dumps(limits, indent=1), "utf-8")
    print(len(scenes), "cenas,", len(manifest), "linhas,", dict(counts))
    print("letras de japonês:", sum(len(F.JP.findall(x["source"])) for s in scenes.values() for x in s))
