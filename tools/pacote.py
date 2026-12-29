"""Monta dist/: o instalador (installer/Setup.cs) com o que é nosso e só as diferenças dos arquivos do jogo. Pela fila.

python -X utf8 tools/pacote.py [--pronto] [ed3|ed4|ed5 ...]     sem nome: os três. Refaz a parte desses jogos e remonta o programa com as que já existirem
Antes de cada jogo roda tools/junta.py e, no ed4, tools/legenda_filme.py (o inglês dos filmes de abertura; o do logotipo só com traducao/escolha.json), a não ser com --pronto (usa work/teste/<jogo>_saida como está): entram o texto de traducao/<jogo>/en e os PNGs de traducao/<jogo>/imagens. A DLL é a de runtime/<jogo>/build.
O jogo original sai de work/game e work/discs, só para leitura. Do jogo, só vão no pacote as pinturas ampliadas (tools/arte.py): ver docs/instalador.md.
"""
import hashlib
import io
import re
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

import desenha_filme
import imagens
import lbdat

ROOT = Path(__file__).resolve().parents[1]
TMP, SETUP, DIST = ROOT / "work/tmp/instalador", ROOT / "installer", ROOT / "dist"
CSC = "C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe"
ARTE = "GAGART.DAT"
NAME = "LegendOfHeroes-Gagharv-English-Setup.exe"
AUTO = "|".join(f"GAGAUTO{n}.DAT" for n in range(1, 6))
GAMES = {  # título, executável, pasta no disco, arquivo que só o disco tem, DLL, pasta dos saves, saves nossos (runtime/<jogo>/src/quick.cpp)
    "ed3": ("The Legend of Heroes III: The White Witch", "Ed3_win.exe", "ED3_XP", "ED3_XP/ED3_DT22.DAT", "ddraw.dll", "ED3_XP/SAVEDATA", "ED3QUICK.DAT|" + AUTO),
    "ed4": ("The Legend of Heroes IV: A Tear of Vermilion", "ED4_XP.EXE", "ED4_XP", "ED4_XP/LIB/PICTURE.DAT", "winmm.dll", "ED4_XP/SaveData", "QUICK.DAT|QSV.TMP|" + AUTO),
    "ed5": ("The Legend of Heroes V: Cagesong of the Ocean", "Ed5_xp.exe", "ED5_XP", "ED5_XP/ED5_DT11.DAT", "ddraw.dll", "ED5_XP", "ED5QUICK.DAT|" + AUTO),
}
SO_NOSSOS = {"LIB/ED4OP1.ovl", "LIB/ED4OP2.ovl"}          # o que <jogo>_saida pode ter sem existir no original
sha = lambda b: hashlib.sha256(b).hexdigest()
win = lambda p: str(p).replace("/", "\\")


def file_sha(path):
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


# ---------------------------------------------------------------- diferenças: trechos copiados do original + bytes novos
# u32 tamanho novo, bytes novos, u32 posição no original, u32 tamanho copiado; de tools/pacote.py do War of Genesis
B = 32  # trechos iguais menores que isto vão como bytes novos


def make(old, new):
    where = {}
    for i in range(0, len(old) - B + 1, B):
        where.setdefault(old[i:i + B], i)
    out, i, lit, n = bytearray(), 0, 0, len(new)

    def emit(end, off, size):
        nonlocal lit
        out.extend(struct.pack("<I", end - lit) + new[lit:end] + struct.pack("<2I", off, size))
        lit = end + size

    shift = 0
    while i + B <= n:
        o = i + shift
        if not (0 <= o and old[o:o + B] == new[i:i + B]):
            o = where.get(new[i:i + B])
            if o is None:
                i += 1
                continue
        while i > lit and o and old[o - 1] == new[i - 1]:
            i, o = i - 1, o - 1
        k = B
        while old[o + k:o + k + 65536] == new[i + k:i + k + 65536] and i + k + 65536 <= n and o + k + 65536 <= len(old):
            k += 65536
        while i + k < n and o + k < len(old) and old[o + k] == new[i + k]:
            k += 1
        emit(i, o, k)
        shift, i = o - i, i + k
    if lit < n:
        emit(n, 0, 0)
    return bytes(out)


def apply(old, d):
    """-> (resultado, quantos bytes são novos)"""
    out, p, fresh = bytearray(), 0, 0
    while p < len(d):
        n, = struct.unpack_from("<I", d, p)
        o, k = struct.unpack_from("<2I", d, p + 4 + n)
        out += d[p + 4:p + 4 + n] + old[o:o + k]
        p, fresh = p + 12 + n, fresh + n
    return bytes(out), fresh


def blocks(e):
    """Trechos comprimidos de uma entrada de `LB DAT`: [(início, fim, dados)]. O ed5 tem paleta de 0x140 bytes antes de alguns, e até dois seguidos."""
    for start in (0, 0x140):
        out, p = [], start
        try:
            while p < len(e):
                d, n = lbdat.unpack(e[p:])
                out.append((p, p + n, d))
                p += n
        except (ValueError, IndexError, struct.error):
            pass
        if out:
            return out
    return []


def recipe(old, new):
    """u32 quantas entradas; cada uma: u32 posição no original, u8 (0 pack, 1 squeeze), u32 tamanho, diferença dos dados abertos. Depois, a diferença
    do arquivo contra o original seguido dessas entradas já comprimidas. Sem abrir as entradas, a arte e o roteiro da Falcom iriam inteiros."""
    parts, ready, fresh = bytearray(), bytearray(), 0
    if old[:8] == new[:8] == lbdat.MAGIC:
        at = struct.unpack_from(f"<{struct.unpack_from('<I', old, 8)[0]}I", old, 16)
        n, pairs = 0, zip(at, imagens.entradas(old), imagens.entradas(new))
        for pos, a, b in pairs:
            if a == b or not a:
                continue
            for (p, _, was), (q, end, now) in zip(blocks(a), blocks(b)):
                how = 1 if lbdat.squeeze(now) == b[q:end] else 0
                if was == now or not how and lbdat.pack(now) != b[q:end]:
                    continue
                d = make(was, now)
                fresh += apply(was, d)[1]
                parts += struct.pack("<IBI", pos + p, how, len(now)) + d
                ready += b[q:end]
                n += 1
        parts = struct.pack("<I", n) + parts
    else:
        parts = bytes(4)
    d = make(old + ready, new)
    back, more = apply(old + ready, d)
    assert back == new
    return bytes(parts) + d, fresh + more


# ---------------------------------------------------------------- o que cada jogo leva
def having(word):
    """III, IV, V: os jogos em que o recurso já existe, lido do código de cada DLL, para o manual não prometer o que falta."""
    return [r for g, r in zip(GAMES, ("III", "IV", "V")) if re.search(rf'(\.|g_){word} =|"{word}"', "".join(f.read_text("utf-8") for f in (ROOT / f"runtime/{g}/src").iterdir()))]


def manual(name):
    """@recurso@ vira a lista de jogos que o têm; linha de recurso que nenhum tem sai do manual."""
    both, out = (" and ", " e ")[name.startswith("LEIA")], []
    for line in (SETUP / name).read_text("utf-8").splitlines():
        for word in re.findall(r"@(\w+)@", line):
            games = having(word)
            line = line.replace(f"@{word}@", both.join(filter(None, (", ".join(games[:-1]), games[-1])))) if games else None
            if not games:
                break
        if line is not None:
            out.append(line)
    return ("\n".join(out) + "\n").replace("%SETUP%", NAME)


MENU_ART_COMMON = (
    "tab_active.png", "tab_inactive.png",
    "arrow_left_normal.png", "arrow_left_hover.png",
    "arrow_right_normal.png", "arrow_right_hover.png",
    "mouse_cursor.png",
)
TITLE_ART_EXTRA = {
    "ed3": (
        "title_bg.jpg", "title_logo.png", "title_pointer.png", "title_item_bg.png", "title_scrim.png", "title_div.png",
        *(f"title_item_{i}_{s}.png" for i in range(5) for s in ("normal", "active")),
    ),
    "ed4": (
        "title_bg.jpg", "title_logo.png", "title_pointer.png", "title_item_bg.png", "title_scrim.png", "title_div.png",
        *(f"title_item_{i}_{s}.png" for i in range(5) for s in ("normal", "active")),
    ),
    "ed5": (
        "title_logo.png", "title_pointer.png", "title_item_bg.png", "title_scrim.png", "title_div.png",
        *(f"title_item_{i}_{s}.png" for i in range(5) for s in ("normal", "active")),
    ),
}


def ours(game):
    """A DLL, os manuais, as licenças e a arte de interface (menu_art/); cópia, porque a DLL pode ser compilada de novo a qualquer hora."""
    out = TMP / game / "nosso"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    dll = GAMES[game][4]
    shutil.copyfile(ROOT / "runtime" / game / "build" / dll, out / dll)
    shutil.copyfile(ROOT / "work/arte" / game / ARTE, out / ARTE)     # falta: rodar tools/arte.py
    art_src = ROOT / "work/menu_art" / game
    art_dst = out / "menu_art"
    for fname in (*MENU_ART_COMMON, *TITLE_ART_EXTRA.get(game, ())):
        p = art_src / fname
        if p.is_file():
            art_dst.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(p, art_dst / fname)
    sf_dir = out / "Soundfont"
    sf_dir.mkdir(parents=True, exist_ok=True)
    (sf_dir / "README.txt").write_text(
        "Place .sf2, .sf3, or .dls SoundFont files in this folder.\r\n"
        "Then open the in-game settings menu (Home / F1) -> Sound -> SoundFont to select one for MIDI music.\r\n"
        "\r\n"
        "Coloque arquivos SoundFont (.sf2, .sf3 ou .dls) nesta pasta.\r\n"
        "Depois abra o menu de ajustes (Home / F1) -> Sound -> SoundFont para escolher qual usar no modo MIDI.\r\n",
        "utf-8-sig",
    )
    for name in ("README.txt", "LEIA-ME.txt", "LICENSES.txt"):
        (out / name).write_text(text_file(name), "utf-8-sig", newline="\r\n")
    return sorted(p for p in out.rglob("*") if p.is_file())


def text_file(name):
    if name != "LICENSES.txt":
        return manual(name)
    fs_sep = "\n\n" + "=" * 78 + "\n5. FLUIDSYNTH (LGPL-2.1-OR-LATER)\n" + "=" * 78 + "\n"
    return (
        (SETUP / name).read_text("utf-8")
        + (ROOT / "runtime/common/LICENSE-FSR1.txt").read_text("utf-8")
        + fs_sep
        + (ROOT / "third_party/fluidsynth/LICENSE").read_text("utf-8")
    )


def pack(game, join):
    title, exe, folder, only, _, saves, modsaves = GAMES[game]
    if join:
        subprocess.run([sys.executable, "-X", "utf8", str(ROOT / "tools/junta.py"), game], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([sys.executable, "-X", "utf8", str(ROOT / "tools/arte.py"), game], check=True, stdout=subprocess.DEVNULL)      # os pontos vêm do que o junta.py deixou em work/teste
    new, orig, disc = ROOT / f"work/teste/{game}_saida", ROOT / "work/game" / game, ROOT / "work/discs" / game
    if join and game == "ed4":
        logo = desenha_filme.escolha().get("logo")
        (new / "LIB/ED4OP2.ovl").unlink(missing_ok=True)     # sem logotipo escolhido, o segundo filme fica como é
        for args in [("ED4OP1.ovl",)] + [("ED4OP2.ovl", logo)] * bool(logo):
            subprocess.run([sys.executable, "-X", "utf8", str(ROOT / "tools/legenda_filme.py"), str(new / "LIB" / args[0]), *args[1:]], check=True, stdout=subprocess.DEVNULL)
    paths = {p.relative_to(orig).as_posix().lower(): p for p in orig.rglob("*") if p.is_file()}
    made = {p.relative_to(new).as_posix() for p in new.rglob("*") if p.is_file() and p.suffix.lower() != ".avi"}      # o filme fica o da pessoa; o inglês vai no .ovl
    if exe not in made:
        raise SystemExit(f"{new}: falta {exe}; rodar tools/junta.py {game}")
    if odd := sorted(r for r in made - SO_NOSSOS if r.lower() not in paths):
        raise SystemExit(f"{new}: não é do jogo nem está em SO_NOSSOS: {', '.join(odd)}")
    lines = [("G", k, win(v)) for k, v in (("title", title), ("exe", exe), ("folder", folder), ("saves", saves), ("modsaves", modsaves))]
    buf, total, fresh, count, arte = io.BytesIO(), 0, 0, 0, []
    nosso = TMP / game / "nosso"
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in [*(new / r for r in sorted(made)), *ours(game)]:
            rel = f.relative_to(new if new in f.parents else nosso).as_posix()
            src, data = paths.get(rel.lower()), f.read_bytes()
            old = src.read_bytes() if src else b""
            if old == data:
                continue
            d, n = recipe(old, data)
            ident = f"{len(lines)}.bin"
            z.writestr(ident, d)
            name = win(src.relative_to(orig)) if src else win(rel)
            lines.append(("F", name, name if src else "-", sha(old) if src else "-", sha(data), len(data), ident))
            total, fresh, count = total + len(data), fresh + n, count + 1
            arte.append((z.getinfo(ident).compress_size, n, name))
        for p in sorted(paths.values()):
            rel = p.relative_to(orig).as_posix()
            there = next(d for d in (f"{folder}/{rel}", rel) if (disc / d).is_file())      # a pasta WAVE do ed3 fica na raiz do disco
            lines.append(("B", win(rel), win(there), file_sha(p), p.stat().st_size))
            assert file_sha(disc / there) == lines[-1][3], rel
        lines.append(("D", win("DISC/" + only), win(only), file_sha(disc / only), (disc / only).stat().st_size))
        table = "\n".join("\t".join(map(str, line)) for line in lines)
        z.writestr("files.txt", table + f"\nG\tversion\t{sha(table.encode())[:12]}")
    (TMP / f"{game}.zip").write_bytes(buf.getvalue())
    print(f"{game}: {count} arquivos trocados ou novos, {total / 1e6:.1f} MB, dos quais {fresh / 1e6:.1f} MB nossos; no pacote: {len(buf.getvalue()) / 1e6:.2f} MB")
    print("   maiores: " + "; ".join(f"{n} {a / 1e3:.0f} KB (aberto {b / 1e3:.0f})" for a, b, n in sorted(arte, reverse=True)[:6]), flush=True)


def compile(target, *more, zips=None):
    zips = [f"/resource:{f},{g}" for g, f in (zips or {g: TMP / f"{g}.zip" for g in GAMES}).items() if f.exists()]
    subprocess.run([CSC, "/nologo", "/target:winexe", "/optimize", "/platform:anycpu", f"/out:{target}", f"/win32manifest:{SETUP / 'app.manifest'}",
                    "/r:System.IO.Compression.dll", "/r:System.Windows.Forms.dll", "/r:System.Drawing.dll", *zips, *more, str(SETUP / "Setup.cs")], check=True)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    names = [a for a in sys.argv[1:] if a != "--pronto"]
    for g in names or GAMES:
        pack(g, "--pronto" not in sys.argv)
    DIST.mkdir(exist_ok=True)
    compile(DIST / NAME)
    for name in ("README.txt", "LEIA-ME.txt", "LICENSES.txt"):
        (DIST / name).write_text(text_file(name), "utf-8-sig", newline="\r\n")
    print(f"{NAME}: {(DIST / NAME).stat().st_size / 1e6:.2f} MB")
