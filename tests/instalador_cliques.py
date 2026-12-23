"""Aperta os botões do instalador por mensagens, numa área de trabalho invisível: o mouse, o teclado e o foco da pessoa não são tocados. Usado por tests/instalador.py."""
import ctypes as C
import os
import time
from ctypes import wintypes as W

u, k = C.WinDLL("user32", use_last_error=True), C.WinDLL("kernel32", use_last_error=True)
acc, ole = C.OleDLL("oleacc"), C.OleDLL("ole32")
u.CreateDesktopW.restype = u.GetThreadDesktop.restype = k.OpenProcess.restype = k.VirtualAllocEx.restype = C.c_void_p
u.SendMessageW.argtypes = u.PostMessageW.argtypes = [W.HWND, W.UINT, C.c_void_p, C.c_void_p]
u.GetDlgItem.restype = u.GetWindow.restype = W.HWND
k.VirtualAllocEx.argtypes = [C.c_void_p, C.c_void_p, C.c_size_t, W.DWORD, W.DWORD]
k.WriteProcessMemory.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p]
WM_SETTEXT, WM_GETTEXT, WM_CLOSE, BM_CLICK, SETSELECTION = 0x0C, 0x0D, 0x10, 0xF5, 0x467
OK, CANCEL = 1, 2
ANSWERS = {"sim": 6, "nao": 7, "cancelar": CANCEL}


class SI(C.Structure):
    _fields_ = [("cb", W.DWORD), ("r", W.LPWSTR), ("desk", W.LPWSTR), ("title", W.LPWSTR), ("n", W.DWORD * 8), ("w", W.WORD * 2), ("r2", C.c_void_p), ("h", W.HANDLE * 3)]


class PI(C.Structure):
    _fields_ = [("proc", W.HANDLE), ("thread", W.HANDLE), ("pid", W.DWORD), ("tid", W.DWORD)]


class Variant(C.Structure):
    _fields_ = [("vt", W.WORD), ("r", W.WORD * 3), ("n", C.c_void_p), ("r2", C.c_void_p)]


def checked(h):
    """O que um leitor de tela ouve: a caixa do .NET não responde a BM_GETCHECK."""
    iid, who, out = (C.c_ubyte * 16).from_buffer_copy(bytes.fromhex("e036 8761 3d3c cf11 810c 00aa 0038 9b71")), C.c_void_p(), Variant()
    acc.AccessibleObjectFromWindow(W.HWND(h), W.DWORD(0xFFFFFFFC), C.byref(iid), C.byref(who))
    table = C.cast(C.cast(who, C.POINTER(C.c_void_p))[0], C.POINTER(C.c_void_p))
    C.WINFUNCTYPE(C.HRESULT, C.c_void_p, Variant, C.POINTER(Variant))(table[14])(who, Variant(vt=3), C.byref(out))      # get_accState
    C.WINFUNCTYPE(C.c_ulong, C.c_void_p)(table[2])(who)
    return bool((out.n or 0) & 0x10)


def text(h):
    b = C.create_unicode_buffer(4096)
    u.SendMessageW(h, WM_GETTEXT, 4096, b)
    return b.value


def kind(h):
    b = C.create_unicode_buffer(200)
    u.GetClassNameW(h, b, 200)
    return b.value


def top(h):
    r = W.RECT()
    u.GetWindowRect(h, C.byref(r))
    return r.top, r.left


def walk(call, *args):
    out = []
    keep = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)(lambda h, _: out.append(h) or True)
    call(*args, keep, 0)
    return out


class Janela:
    def __init__(self, exe, *args, env):
        self.exe, self.args, self.env = str(exe), args, env

    def __enter__(self):
        name = f"gag_{os.getpid()}"
        self.before = u.GetThreadDesktop(k.GetCurrentThreadId())
        self.desk = u.CreateDesktopW(name, None, None, 0, 0x10000000, None)
        assert self.desk and u.SetThreadDesktop(C.c_void_p(self.desk)), C.get_last_error()
        ole.CoInitializeEx(None, 0)
        si, self.p = SI(desk=name), PI()
        si.cb = C.sizeof(si)
        line = C.create_unicode_buffer(" ".join([f'"{self.exe}"', *self.args]))
        env = C.create_unicode_buffer("\0".join(f"{a}={b}" for a, b in self.env.items()) + "\0")
        assert k.CreateProcessW(None, line, None, None, False, 0x400, env, None, C.byref(si), C.byref(self.p)), C.get_last_error()
        self.main = self.espera(lambda: next((h for h in self.janelas() if "Gagharv" in text(h)), None), 60)
        self.espera(lambda: self.botao("English") or self.botao("Português"), 30)
        time.sleep(1)                                    # Shown procura os jogos
        return self

    def __exit__(self, *_):
        if self.saiu(0) is None:
            k.TerminateProcess(C.c_void_p(self.p.proc), 1)      # só o processo aberto aqui
            k.WaitForSingleObject(C.c_void_p(self.p.proc), 5000)
        u.SetThreadDesktop(C.c_void_p(self.before))
        u.CloseDesktop(C.c_void_p(self.desk))

    def saiu(self, seconds):
        code = W.DWORD()
        k.WaitForSingleObject(C.c_void_p(self.p.proc), int(seconds * 1000))
        k.GetExitCodeProcess(C.c_void_p(self.p.proc), C.byref(code))
        return None if code.value == 259 else code.value

    def espera(self, what, seconds):
        end = time.time() + seconds
        while time.time() < end:
            if got := what():
                return got
            assert self.saiu(0) is None, "o instalador fechou"
            time.sleep(.05)
        raise AssertionError(("passou do tempo", [(text(h), [text(c)[:1500] for c in self.filhos("", h) if text(c)]) for h in self.janelas() if h != self.main]))

    def janelas(self):
        """As janelas visíveis do instalador."""
        def ours(h):
            pid = W.DWORD()
            u.GetWindowThreadProcessId(h, C.byref(pid))
            return pid.value == self.p.pid and u.IsWindowVisible(h)
        return [h for h in walk(u.EnumDesktopWindows, C.c_void_p(self.desk)) if ours(h)]

    def filhos(self, sort, h=None):
        return sorted((c for c in walk(u.EnumChildWindows, h or self.main) if sort in kind(c).upper()), key=top)

    # ---- a janela principal
    def titulo(self):
        return text(self.main)

    def botao(self, name):
        return next((h for h in self.filhos("BUTTON") if text(h) == name), None)

    def ativo(self, name, title=None):
        h = next(h for h in self.linha(title, "BUTTON") if text(h) == name) if title else self.botao(name)
        return bool(h and u.IsWindowEnabled(h))

    def aperta(self, name, pergunta=False):
        """Volta depois que o botão fez o que faz; com pergunta, na hora, porque ele abre outra janela."""
        assert self.ativo(name), (name, "apagado")
        (u.PostMessageW if pergunta else u.SendMessageW)(self.botao(name), BM_CLICK, 0, 0)

    def fecha(self):
        u.PostMessageW(self.main, WM_CLOSE, 0, 0)

    def fase(self):
        return text(self.filhos("STATIC")[-1])

    # ---- as linhas de um jogo: o que fica entre a caixa dele e a do seguinte
    def jogos(self):
        return [text(h) for h in self.filhos("BUTTON") if text(h).startswith("The Legend of Heroes")]

    def linha(self, title, sort):
        boxes = [h for h in self.filhos("BUTTON") if text(h).startswith("The Legend of Heroes")]
        i = [text(h) for h in boxes].index(title)
        low, high = top(boxes[i])[0], top(boxes[i + 1])[0] if i + 1 < len(boxes) else 1 << 30
        return [h for h in self.filhos(sort) if low <= top(h)[0] < high]

    def marcado(self, title):
        return checked(self.linha(title, "BUTTON")[0])

    def marca(self, title):
        u.SendMessageW(self.linha(title, "BUTTON")[0], BM_CLICK, 0, 0)

    def campo(self, title, i):
        return text(self.linha(title, "EDIT")[i])

    def disse(self, title):
        return self.campo(title, 2)

    # ---- as janelas do Windows que ela abre
    def dialogo(self):
        return self.espera(lambda: next((h for h in self.janelas() if h != self.main and kind(h) == "#32770"), None), 60)

    def sai(self, d, button):
        h = self.espera(lambda: u.GetDlgItem(d, button), 10)
        self.espera(lambda: u.IsWindowEnabled(h), 10)
        u.PostMessageW(h, BM_CLICK, 0, 0)
        self.espera(lambda: d not in self.janelas() and u.IsWindowEnabled(self.main), 30)

    def pasta(self, title, folder, ok=True):
        u.PostMessageW(next(h for h in self.linha(title, "BUTTON") if text(h) == "Pasta..."), BM_CLICK, 0, 0)
        d = self.dialogo()
        time.sleep(1)                                    # a árvore de pastas monta depois
        path = C.create_unicode_buffer(str(folder))
        proc = k.OpenProcess(0x28, False, self.p.pid)    # o texto tem de estar na memória do instalador
        at = k.VirtualAllocEx(proc, None, C.sizeof(path), 0x3000, 4)
        assert at and k.WriteProcessMemory(proc, at, path, C.sizeof(path), None), C.get_last_error()
        u.SendMessageW(d, SETSELECTION, 1, at)
        k.CloseHandle(C.c_void_p(proc))
        time.sleep(1)
        self.sai(d, OK if ok else CANCEL)

    def iso(self, title, path, ok=True):
        u.PostMessageW(next(h for h in self.linha(title, "BUTTON") if text(h) == "ISO..."), BM_CLICK, 0, 0)
        d = self.dialogo()
        field = self.espera(lambda: next((h for h in self.filhos("EDIT", d) if kind(h) == "Edit" and u.IsWindowVisible(h)), None), 30)
        time.sleep(1)
        u.SendMessageW(field, WM_SETTEXT, None, C.create_unicode_buffer(str(path)))
        self.sai(d, OK if ok else CANCEL)

    def responde(self, answer):
        d = self.dialogo()
        assert "saves automáticos" in " ".join(map(text, self.filhos("STATIC", d)))
        u.PostMessageW(self.espera(lambda: u.GetDlgItem(d, ANSWERS[answer]), 10), BM_CLICK, 0, 0)
        self.espera(lambda: d not in self.janelas(), 30)
