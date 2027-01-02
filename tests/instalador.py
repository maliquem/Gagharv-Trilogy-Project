"""Testa o instalador de dist/ sobre cópias dos jogos, numa pasta com acento e espaço. Pela fila, depois de tools/pacote.py.

python -X utf8 tests/instalador.py ed3|ed4|ed5 [parte ...]      partes: basico recusa quebra leitura disco janela cliques; sem nome: todas
As cópias ficam em work/tmp/instalador/teste e são apagadas no fim; o que o instalador não troca é ligação física do original (até 9 GB novos).
A pasta de saves da pessoa é outra, de mentira: nada toca em AppData.
"""
import ctypes
import getpass
import os
import shutil
import stat
import subprocess
import sys
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import pacote

GAME = sys.argv[1]
TITLE, EXE, FOLDER, ONLY, DLL, SAVES, MODSAVES = pacote.GAMES[GAME]
BASE = pacote.TMP / "teste" / GAME
DIR, NEW = BASE / "Coleção São João" / FOLDER, BASE / "Do disco é" / FOLDER
SETUP, OTHER = ROOT / "dist" / pacote.NAME, BASE / "Outra-Setup.exe"
ORIG, OUT, OURS = ROOT / "work/game" / GAME, ROOT / f"work/teste/{GAME}_saida", pacote.TMP / GAME / "nosso"
ISO, OPEN = next((ROOT / "Jogos").glob(f"* {({'ed3': 'III', 'ed4': 'IV', 'ed5': 'V'})[GAME]} - *.iso")), ROOT / "work/discs" / GAME
USER = BASE / "usuário"
MINE = USER / "Application Data/FALCOM" / SAVES
PATCH = pacote.zipfile.ZipFile(pacote.TMP / f"{GAME}.zip").read("files.txt").decode()
LINES = [x.split("\t") for x in PATCH.split("\n")]
seen = {}


def tree(where, fresh=False):
    """{caminho: soma} de arquivos e pastas; relê só o que mudou de tamanho, hora ou número no disco, a não ser no fim."""
    out = {}
    for p in where.rglob("*"):
        rel, s = p.relative_to(where).as_posix(), p.stat()
        if p.is_dir():
            out[rel] = "pasta"
            continue
        key = s.st_size, s.st_mtime_ns, s.st_ino
        if fresh or key not in seen:
            seen[key] = pacote.file_sha(p)
        out[rel] = seen[key]
    return out


def same(want, what, fresh=False, ours=False, where=None):
    got = {k: v for k, v in tree(where or DIR, fresh).items() if not (ours and k.split("/")[0] == "gagharv_patch")}
    bad = [k for k in got.keys() | want.keys() if got.get(k) != want.get(k)]
    assert not bad, (what, len(bad), sorted(bad)[:6])


def env(**more):
    return {**os.environ, "USERPROFILE": str(USER), **more}


def setup(*args, exe=SETUP, ok=True, where=None, **more):
    r = subprocess.run([str(exe), "/quiet", "/lang", "pt", *map(str, args), str(where or DIR)], capture_output=True, env=env(**more))
    text = r.stdout.decode("utf-8").strip()
    assert (r.returncode == 0) == ok, (args, r.returncode, text)
    return text.replace("\r\n", " ")


def stop(point, *args, exe=SETUP, where=None):
    """Encerra o instalador, pelo PID, no ponto pedido."""
    p = subprocess.Popen([str(exe), "/quiet", *map(str, args), str(where or DIR)], stdout=subprocess.PIPE, env=env(GAG_SETUP_STOP=point))
    line = p.stdout.readline().decode()
    assert line.startswith("stopped at " + point), (point, line, p.poll())
    p.kill()
    p.wait()


def say(text):
    print(f"  {time.time() - START:5.0f} s  {text}", flush=True)


def with_dirs(files):
    out = dict(files)
    for k in files:
        for parent in list(Path(k).parents)[:-1]:
            out.setdefault(parent.as_posix(), "pasta")
    return out


def installed(before, disc=False):
    """O que a pasta tem de ter: o original, por cima o que insert.py gerou, por cima o nosso; e o dado do DVD."""
    names = {k.lower(): k for k in before}
    files = {f.relative_to(OUT).as_posix(): f for f in OUT.rglob("*") if f.is_file() and f.suffix.lower() != ".avi"} | {f.relative_to(OURS).as_posix(): f for f in OURS.rglob("*") if f.is_file()}
    if disc:
        files["DISC/" + ONLY] = OPEN / ONLY
    return with_dirs({**before, **{names.get(k.lower(), k): tree(f.parent)[f.name] for k, f in files.items()}})


def other_version():
    """Um segundo pacote: a DLL muda, um arquivo do jogo deixa de ser trocado e entra um novo."""
    if OTHER.exists():
        return other_version.answer
    src, out = pacote.TMP / f"{GAME}.zip", BASE / "outra.zip"
    lines = [list(x) for x in LINES]
    dll = next(x for x in lines if x[0] == "F" and x[1] == DLL)
    gone = min((x for x in lines if x[0] == "F" and x[1] == x[2] and x[1] != EXE), key=lambda x: int(x[5]))
    data = b"outra DLL"
    with zipfile.ZipFile(src) as a, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as b:
        for n in a.namelist():
            if n not in ("files.txt", dll[6]):
                b.writestr(n, a.read(n))
        b.writestr(dll[6], bytes(4) + len(data).to_bytes(4, "little") + data + bytes(8))
        lines.remove(gone)
        dll[4:6] = pacote.sha(data), str(len(data))
        lines.append(["F", "gag_novo\\novo.txt", "-", "-", *dll[4:]])
        lines[[x[:2] for x in lines].index(["G", "version"])][2] = "outra"
        b.writestr("files.txt", "\n".join("\t".join(x) for x in lines))
    pacote.compile(OTHER, zips={GAME: out})
    other_version.answer = gone[1].replace("\\", "/"), pacote.sha(data)
    return other_version.answer


def estraga(path):
    """Um byte trocado no meio, no mesmo tamanho."""
    with open(path, "r+b") as f:
        f.seek(path.stat().st_size // 2)
        b = f.read(1)
        f.seek(-1, 1)
        f.write(bytes([b[0] ^ 1]))


def put(files):
    for k, v in files.items():
        k.parent.mkdir(parents=True, exist_ok=True)
        k.write_bytes(v)


def basico(clean):
    """Instala com o ISO, confere, conserta, atualiza sem pedir o disco, remove, saves e ajustes."""
    game_saves = {MINE / n: b"save " + n.encode() for n in ("ED3SD000.DAT", "000.sav", "ED5SD000.DAT")}
    mod = {DIR / "gagharv_runtime.ini": b"ajuste", DIR / "gagharv_options.ini": b"opcao", **{MINE / n: b"auto" for n in MODSAVES.split("|")}}
    put(game_saves)
    want = installed(clean, True)
    text = setup("/install", "/disc", ISO)
    same(want, "instalado", ours=True)
    say(f"instala com o ISO: igual, byte a byte, a insert.py mais o dado do DVD. {text}")
    assert "Tudo certo" in setup("/verify")
    good = (DIR / DLL).read_bytes()
    (DIR / DLL).write_bytes(good[:-1] + b"?")
    assert DLL in setup("/verify", ok=False)
    setup("/install")
    (DIR / DLL).write_bytes(b"outra vez")
    setup("/install")
    assert (DIR / DLL).read_bytes() == good and [(DIR / "gagharv_patch/changed" / (DLL + n)).read_bytes() for n in ("", ".2")] == [good[:-1] + b"?", b"outra vez"]
    shutil.rmtree(DIR / "gagharv_patch/changed")
    same(want, "consertado", ours=True)
    say("confere: acusa um byte mudado, e instalar de novo conserta e guarda o que estava lá, também na segunda vez")

    gone, sum_ = other_version()
    setup("/install", exe=OTHER)
    same(with_dirs({**want, DLL: sum_, gone: clean[gone], "gag_novo/novo.txt": sum_}), "atualizado", ours=True)
    setup("/verify", exe=OTHER)
    setup("/install")
    same(want, "de volta à primeira", ours=True)
    say("atualiza por cima sem pedir o disco, e volta: cada versão exata, sem sobra da outra")

    put({**mod, DIR / "gagharv_runtime.log": b"log", DIR / "gagharv_crash.log": b"queda", DIR / "photos/foto.png": b"foto"})
    setup("/remove")
    kept = with_dirs({**clean, "photos/foto.png": pacote.sha(b"foto")})
    same({**kept, "gagharv_runtime.ini": pacote.sha(b"ajuste"), "gagharv_options.ini": pacote.sha(b"opcao")}, "removido", fresh=True)
    assert all(k.read_bytes() == v for k, v in {**game_saves, **mod}.items())
    say("remove: idêntico ao original (tudo relido); saves, ajustes e foto ficaram")
    text = setup("/install")
    assert "ainda pede o DVD" in text and "não abre de uma pasta" not in text, text        # a pasta do teste tem acento
    same({**installed(clean), **kept, **installed(clean), "gagharv_runtime.ini": pacote.sha(b"ajuste"), "gagharv_options.ini": pacote.sha(b"opcao")}, "sem disco", ours=True)
    setup("/remove", "/purge")
    same(kept, "removido com /purge")
    assert not any(k.exists() for k in mod) and all(k.read_bytes() == v for k, v in game_saves.items())
    assert setup("/remove", ok=False)
    say("sem o disco, instala e avisa que o DVD ainda é pedido; remove com /purge: automáticos, rápido e ajustes saem, os saves do jogo e a foto ficam")
    shutil.rmtree(DIR / "photos")


def recusa(clean):
    """O que não pode começar: nada muda na pasta."""
    small = min((x for x in LINES if x[0] == "F" and x[1] == x[2] and x[1] != EXE), key=lambda x: int(x[5]))[1]
    for f in (DIR / EXE, DIR / small):
        data = f.read_bytes()
        half = len(data) // 2
        f.write_bytes(data[:half] + bytes([data[half] ^ 1]) + data[half + 1:])
        text = setup("/install", ok=False)
        same({**clean, f.relative_to(DIR).as_posix(): pacote.file_sha(f)}, "original alterado")
        f.write_bytes(data)
        say(f"1 byte mudado em {f.name}: {text}")
    (DIR / small).rename(BASE / "fora")
    say("arquivo que falta: " + setup("/install", ok=False))
    (BASE / "fora").rename(DIR / small)
    text = setup("/install", "/disc", ISO, ok=False, GAG_SETUP_FREE="3000000")
    same(clean, "sem espaço")
    say("sem espaço (simulado): " + text)
    k = ctypes.windll.kernel32
    k.CreateFileW.restype = ctypes.c_void_p
    h = k.CreateFileW(str(DIR / EXE), 0x80000000, 1, None, 3, 0, None)
    text = setup("/install", ok=False)
    k.CloseHandle(ctypes.c_void_p(h))
    same(clean, "em uso")
    say("arquivo em uso: " + text)
    (DIR / "README.txt").mkdir()                                                    # a troca falha no meio
    text = setup("/install", ok=False)
    (DIR / "README.txt").rmdir()
    assert "como era antes" in text, text
    same(clean, "falha no meio")
    say("falha no meio da troca: " + text)
    for bad in (ROOT / "docs", next(p for p in (ROOT / "Jogos").glob("*.iso") if p != ISO)):
        say("disco errado: " + setup("/install", "/disc", bad, ok=False))
    (BASE / "ruim" / ONLY).parent.mkdir(parents=True)
    with open(BASE / "ruim" / ONLY, "wb") as f:
        f.truncate((OPEN / ONLY).stat().st_size)
    text = setup("/install", "/disc", BASE / "ruim", ok=False)
    same(clean, "disco estragado")
    setup("/install")
    setup("/install", "/disc", BASE / "ruim", ok=False)
    shutil.rmtree(BASE / "ruim")
    assert "Tudo certo" in setup("/verify")
    other_version()
    (DIR / "gag_novo/novo.txt").mkdir(parents=True)
    assert "voltou ao original" in setup("/install", exe=OTHER, ok=False)
    (DIR / "gag_novo/novo.txt").rmdir()
    (DIR / "gag_novo").rmdir()
    same(clean, "atualização que falha")
    say("dado do disco estragado: " + text + " Já instalado: a tradução continua. Atualização que falha: volta ao original.")
    assert setup("/install", "/game", GAME, ok=False, where=BASE) and setup("/verify", ok=False) and setup("/remove", ok=False)
    (DIR / DLL).write_bytes(b"de outro programa")
    setup("/install")
    setup("/install")
    setup("/remove")
    assert (DIR / DLL).read_bytes() == b"de outro programa"
    (DIR / DLL).unlink()
    same(clean, "dll de outro programa")
    say(f"{DLL} de outro programa volta na remoção")
    setup("/install")
    changed = next(p for p in (DIR / "gagharv_patch/original").rglob("*") if p.is_file())
    data, full = changed.read_bytes(), tree(DIR)
    changed.unlink()
    assert setup("/remove", ok=False) and setup("/install", ok=False)
    changed.write_bytes(data)
    assert tree(DIR) == full, "mudou sem a cópia de segurança"
    setup("/remove")
    same(clean, "depois de devolver a cópia")
    say("cópia de segurança sumida: recusa remover e atualizar, sem mudar nada")


def quebra(clean):
    """Encerrado no meio: instalar de novo termina, remover desfaz."""
    want = installed(clean)
    other_version()
    for point in ("prepare", "restored", "planned", "swap", "swapped"):
        for end in ("/install", "/remove"):
            stop(point, "/install")
            if point == "prepare":                                                   # nada mudou ainda: não há o que remover
                assert setup("/remove", ok=False)
                same(clean, "parado antes da troca", ours=True)
            else:
                assert setup("/verify", ok=False)
            if end == "/install" or point == "prepare":
                setup("/install")
                same(want, "retomado de " + point, ours=True)
            setup("/remove")
            same(clean, f"{end} depois de {point}")
    say("primeira instalação encerrada em 5 pontos: retomada e desfeita em cada um")
    for point in ("prepare", "restore", "restored", "swap"):
        for end in ("/install", "/remove"):
            setup("/install", exe=OTHER)
            stop(point, "/install")
            if end == "/install":
                setup("/install")
                same(want, "atualização retomada de " + point, ours=True)
            setup("/remove")
            same(clean, "atualização desfeita de " + point)
    say("atualização encerrada em 4 pontos: retomada e desfeita")
    setup("/install")
    stop("restore", "/remove")
    setup("/remove")
    same(clean, "remoção retomada", fresh=True)
    say("remoção encerrada no meio: retomada; idêntico ao original (tudo relido)")


def leitura(clean):
    """Arquivos só leitura e pasta sem permissão de escrita."""
    files = [p for p in DIR.rglob("*") if p.is_file() and p.stat().st_nlink == 1]    # a ligação física mudaria o atributo do original
    for p in files:
        p.chmod(stat.S_IREAD)
    before = {p: (p.stat().st_mtime_ns // 1000, p.stat().st_file_attributes & 1) for p in files}
    setup("/install")
    same(installed(clean), "só leitura", ours=True)
    setup("/remove")
    same(clean, "só leitura, removido")
    bad = [p for p in files if (p.stat().st_mtime_ns // 1000, p.stat().st_file_attributes & 1) != before[p]]
    assert not bad, bad[:5]
    for p in files:
        p.chmod(stat.S_IWRITE)
    say("arquivos só leitura: instala, e a remoção devolve também o atributo e a data")
    user, icacls = getpass.getuser(), os.environ["SystemRoot"] + "\\System32\\icacls.exe"
    inner = [DIR / "LIB"] if GAME == "ed4" else []
    for where in (DIR, *inner):
        subprocess.run([icacls, str(where), "/deny", f"{user}:(OI)(CI)(W,D,DC)"], check=True, capture_output=True)
        try:
            text = setup("/install", ok=False)
        finally:
            subprocess.run([icacls, str(where), "/remove:d", user], check=True, capture_output=True)
        same(clean, "sem permissão em " + where.name)
        say(f"sem permissão de escrita em {where.name}: {text}")


def disco(clean):
    """O jogo inteiro a partir do ISO e da pasta de disco; encerrado no meio da cópia."""
    want = installed(clean, True)
    assert "não está instalado" in setup("/install", "/game", GAME, ok=False, where=NEW) and not NEW.exists()
    stop("copy", "/install", "/game", GAME, "/disc", ISO, where=NEW)
    setup("/remove", "/game", GAME, where=NEW)
    assert not list(NEW.rglob("*")), list(NEW.rglob("*"))[:5]
    say("pasta nova, encerrado no meio da cópia: Remover deixa a pasta vazia")
    stop("disc", "/install", "/game", GAME, "/disc", ISO, where=NEW)
    (NEW / "README.txt").mkdir()                                                    # a troca falha no meio
    text = setup("/install", "/game", GAME, "/disc", ISO, ok=False, where=NEW)
    (NEW / "README.txt").rmdir()
    assert "como era antes" in text and not list(NEW.rglob("*")), (text, list(NEW.rglob("*"))[:5])
    say("pasta nova, retomada que falha: a pasta volta a ficar vazia. " + text)
    stop("copy", "/install", "/game", GAME, "/disc", ISO, where=NEW)
    assert "não está instalado" in setup("/install", "/game", GAME, ok=False, where=NEW)
    other, journal, before = next(g for g in pacote.GAMES if g != GAME), NEW / "gagharv_patch/journal.txt", tree(NEW)
    for what in ("/install", "/verify", "/remove"):
        assert "outro jogo" in setup(what, "/game", other, "/disc", ISO, ok=False, where=NEW)
    assert tree(NEW) == before
    state, rest = journal.read_bytes().split(b"\r\n", 1)
    assert state.endswith(b"\t" + GAME.encode()), state
    journal.write_bytes(state.rsplit(b"\t", 1)[0] + b"\r\n" + rest)                  # como os instaladores de antes anotavam
    say("pasta de um jogo pela metade: o outro jogo não instala, não confere e não remove ali; anotação sem o nome do jogo continua valendo")
    stop("disc", "/install", "/game", GAME, "/disc", ISO, where=NEW)
    assert journal.read_bytes().split(b"\r\n", 1)[0] == state
    stop("swap", "/install", "/game", GAME, "/disc", ISO, where=NEW)
    text = setup("/install", "/game", GAME, where=NEW)
    same(want, "do ISO", ours=True, where=NEW)
    say("pasta nova, encerrado em 3 pontos e retomado: igual ao jogo instalado mais a tradução. " + text)
    setup("/verify", where=NEW)
    setup("/remove", where=NEW)
    same(clean, "do ISO, removido", fresh=True, where=NEW)
    say("Remover: fica o jogo em japonês, igual ao que o instalador da Falcom põe")
    stop("disc", "/install", "/disc", OPEN)
    setup("/remove")
    same(clean, "desfeito no meio do dado do disco")
    setup("/install", "/disc", OPEN)
    same(want, "da pasta de disco", ours=True)
    estraga(DIR / "DISC" / ONLY)
    text = setup("/verify", ok=False)
    assert ONLY.replace("/", "\\") in text and "Escolha o arquivo ISO" in text, text
    text = setup("/install")
    assert "está estragado. Escolha o arquivo ISO" in text, text
    setup("/install", "/disc", OPEN)
    same(want, "dado do disco copiado de novo", ours=True)
    assert "Tudo certo" in setup("/verify")
    say("dado do disco estragado no mesmo tamanho: conferir acusa, instalar pede o disco, e com ele conserta")
    setup("/remove")
    same(clean, "removido com o disco")
    say("da pasta com os arquivos do disco: igual; encerrado no meio e desfeito")


def janela(clean):
    """Os mesmos trabalhos pela janela, escondida."""
    exe = BASE / "janela.exe"
    pacote.compile(exe, "/main:Shots", str(ROOT / "tests/instalador_fotos.cs"))

    def act(what, disc=""):
        r = subprocess.run([str(exe), "roda", GAME, what, str(DIR), str(disc)], capture_output=True, env=env(), timeout=300)
        assert r.returncode == 0, r.stderr.decode("utf-8", "replace")
        return r.stdout.decode("cp850", "replace").strip()
    act("install", ISO)
    same(installed(clean, True), "pela janela", ours=True)
    good = act("verify")
    (DIR / DLL).write_bytes(b"?")
    bad = act("verify")
    assert not good.startswith("erro") and bad.startswith("erro") and DLL in bad, (good, bad)
    act("remove")
    same({**clean, "gagharv_patch": "pasta", "gagharv_patch/changed": "pasta", "gagharv_patch/changed/" + DLL: pacote.sha(b"?")}, "removido pela janela")
    shutil.rmtree(DIR / "gagharv_patch")
    say("pela janela: instala com o ISO, confere, acusa o arquivo mudado e remove")


def cliques(clean):
    """O programa de verdade, numa área de trabalho que ninguém vê: cada botão apertado por mensagem, sem mouse nem teclado."""
    from instalador_cliques import Janela
    mod = {DIR / "gagharv_runtime.ini": b"ajuste", **{MINE / n: b"auto" for n in MODSAVES.split("|")}}
    mine = {MINE / n: b"save " + n.encode() for n in ("ED3SD000.DAT", "000.sav", "ED5SD000.DAT")}
    put(mine)
    (USER / "Desktop").mkdir(parents=True, exist_ok=True)      # sem ela o Windows não abre a janela de pastas
    with Janela(SETUP, "/lang", "pt", env=env()) as w:
        assert w.titulo() == "Gagharv Trilogy - versão em inglês", w.titulo()
        w.aperta("English")
        assert w.titulo() == "Gagharv Trilogy - English version" and w.botao("Install / Update") and w.botao("Remove")
        w.aperta("Português")
        assert w.botao("Instalar / Atualizar")
        for title in w.jogos():                          # a pessoa pode ter o jogo instalado: aqui, só a cópia do teste
            if w.marcado(title):
                w.marca(title)
        assert not any(map(w.marcado, w.jogos())) and not any(w.ativo(x) for x in ("Instalar / Atualizar", "Conferir", "Remover"))
        w.marca(TITLE)
        assert w.marcado(TITLE)
        w.marca(TITLE)
        assert not w.marcado(TITLE)
        say(f"cliques: idioma, ida e volta; caixas de {len(w.jogos())} jogo(s); sem marca, os três botões ficam apagados")

        w.pasta(TITLE, DIR, False)
        assert not w.marcado(TITLE) and w.campo(TITLE, 0) != str(DIR)
        strange = BASE / "日本"
        strange.mkdir(exist_ok=True)
        w.pasta(TITLE, strange)
        assert "não abre de uma pasta" in w.disse(TITLE), w.disse(TITLE)
        w.pasta(TITLE, DIR)
        assert "não abre de uma pasta" not in w.disse(TITLE), w.disse(TITLE)
        assert w.campo(TITLE, 0) == str(DIR) and w.marcado(TITLE) and "Jogo original" in w.disse(TITLE), w.disse(TITLE)
        w.iso(TITLE, ISO, False)
        w.iso(TITLE, ISO)
        assert w.campo(TITLE, 1) == str(ISO) and w.ativo("Instalar / Atualizar") and not w.ativo("Remover"), w.campo(TITLE, 1)
        say("cliques: Pasta e ISO, com OK e com Cancelar; pasta em japonês avisa que o jogo não abre, com acento não")

        def faz(button, answer=None):
            assert [t for t in w.jogos() if w.marcado(t)] == [TITLE] and w.campo(TITLE, 0) == str(DIR)
            w.aperta(button, answer is not None)
            if answer:
                w.responde(answer)
                time.sleep(1)                            # o trabalho começa depois que a pergunta fecha
            w.espera(lambda: w.ativo("English"), 300)
            return w.disse(TITLE)
        w.aperta("Instalar / Atualizar")
        w.espera(lambda: "Copiando" in w.fase() or "Preparando" in w.fase(), 120)
        assert not w.ativo("English") and not w.ativo("Instalar / Atualizar")
        w.fecha()
        w.espera(lambda: w.ativo("English"), 300)
        assert "Não foi instalado" in w.disse(TITLE) and "Você pediu para parar" in w.disse(TITLE), w.disse(TITLE)
        same(clean, "fechado durante a instalação")
        say("cliques: fechar durante a instalação para, desfaz e deixa a janela aberta com o aviso")

        assert "está instalada" in faz("Instalar / Atualizar"), w.disse(TITLE)
        same(installed(clean, True), "pelos cliques", ours=True)
        assert "Tudo certo" in faz("Conferir") and not w.ativo("ISO...", TITLE)
        estraga(DIR / "DISC" / ONLY)
        assert "Escolha o arquivo ISO" in faz("Conferir") and w.ativo("ISO...", TITLE) and w.ativo("DVD...", TITLE), w.disse(TITLE)
        assert "está instalada" in faz("Instalar / Atualizar") and not w.ativo("ISO...", TITLE), w.disse(TITLE)
        same(installed(clean, True), "consertado pelos cliques", ours=True)
        put(mod)
        faz("Remover", "cancelar")
        assert w.ativo("Remover")
        assert all(k.exists() for k in mod) and (DIR / "gagharv_patch").exists()
        assert "como era antes" in faz("Remover", "nao"), w.disse(TITLE)
        same({**clean, "gagharv_runtime.ini": pacote.sha(b"ajuste")}, "removido sem apagar")
        assert all(k.read_bytes() == v for k, v in {**mod, **mine}.items())
        assert "está instalada" in faz("Instalar / Atualizar")
        assert "como era antes" in faz("Remover", "sim")
        same(clean, "removido apagando", fresh=True)
        assert not any(k.exists() for k in mod) and all(k.read_bytes() == v for k, v in mine.items())
        assert not w.ativo("Remover")
        say("cliques: Instalar, Conferir e Remover; dado do disco estragado libera ISO e DVD e se conserta; Cancelar não faz nada, Não guarda os saves do mod, Sim apaga; os saves do jogo ficam nos dois")
        w.fecha()
        assert w.saiu(20) == 0
        say("cliques: fechar parado sai com código 0")


def copy_game(where):
    """O que o instalador troca é cópia; o resto, ligação física, que não ocupa espaço."""
    changed = {x[1].replace("\\", "/") for x in LINES if x[0] == "F"}
    for p in ORIG.rglob("*"):
        to = where / p.relative_to(ORIG)
        if p.is_dir():
            to.mkdir(parents=True, exist_ok=True)
            continue
        to.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(p, to) if p.relative_to(ORIG).as_posix() in changed or p.stat().st_file_attributes & 1 else os.link(p, to)


if __name__ == "__main__":
    START = time.time()
    parts = sys.argv[2:] or ["basico", "recusa", "quebra", "leitura", "disco", "janela", "cliques"]
    print(GAME, " ".join(parts), flush=True)
    assert not BASE.exists(), f"sobrou {BASE}: apagar antes"
    try:
        copy_game(DIR)
        clean = tree(DIR, True)
        say(f"cópia pronta, {len(clean)} itens")
        for part in parts:
            globals()[part](clean)
            shutil.rmtree(NEW.parent, ignore_errors=True)
        print("tudo certo", flush=True)
    finally:
        for p in BASE.rglob("*"):
            if p.is_file() and p.stat().st_file_attributes & 1:
                p.chmod(stat.S_IWRITE)
        shutil.rmtree(BASE)
