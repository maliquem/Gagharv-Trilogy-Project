"""Filmes do IV: no ED4OP1, o inglês do TSV no lugar dos 10 textos queimados; no ED4OP2, o logotipo.

py -X utf8 tools/desenha_filme.py SAIDA.avi      ED4OP1 (precisa do ffmpeg; o som é copiado); a fonte é a de traducao/escolha.json
py -X utf8 tools/desenha_filme.py SAIDA.avi B    ED4OP2 com o logotipo na versão A, B ou C
"""
import csv
import json
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import desenha
from desenha_logo import JOGOS, VERSOES, dilata, espalha, letras

ROOT = Path(__file__).resolve().parent.parent
LIB = ROOT / "work" / "game" / "ed4" / "LIB"
W, H, FPS = 544, 320, 30                  # 30 de verdade: o r_frame_rate do arquivo diz 60
# quadros em que cada texto japonês começa a surgir, em que fica nítido e em que já sumiu, medidos (mesma ordem do TSV)
QUANDO = [(1678, 1712, 1929), (1974, 2022, 2241), (2264, 2319, 2550), (2646, 2684, 3000), (3060, 3121, 3435), (3500, 3544, 3846), (3954, 3986, 4125),
          (4146, 4189, 4365), (4367, 4429, 4590), (4632, 4703, 4920)]
# intervalos limpos de cada plano sobre pintura (sem cortes nem clarões brancos) para reconstrução temporal do fundo
PLANOS_OP1 = [(1670, 1932), (1966, 2258), (2258, 2516), (2680, 3054), (3082, 3412), (3512, 3810)]
PRETO = 3950                                             # daqui em diante o fundo é preto: apagar é pintar


def escolha():
    """Fontes e logotipo escolhidos, gravados por tools/imagens_finais.py: narracao, painel e logo. Vazio antes da escolha."""
    p = ROOT / "traducao" / "escolha.json"
    return json.loads(p.read_text("utf-8")) if p.exists() else {}


def textos(fonte=None):
    """(surge, nítido, some, caixa, letra, sombra) de cada texto."""
    with (ROOT / "traducao" / "ed4" / "imagens.tsv").open(encoding="utf-8") as f:
        rows = [r for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE) if r["imagem"].startswith("LIB/ED4OP1")]
    assert len(rows) == len(QUANDO)
    fonte = fonte or escolha().get("narracao", desenha.FONTE)
    todas = [s for r in rows for s in r["inglês"].replace("--", "\u2014").split("{N}")]
    fonte = next(f for f in (ImageFont.truetype(fonte, k) for k in range(17, 9, -1)) if max(map(f.getlength, todas)) <= W - 8)
    for quando, r in zip(QUANDO, rows):
        x, y, w, h = (int(r[k]) for k in ("x", "y", "largura", "altura"))
        linhas = r["inglês"].replace("--", "\u2014").split("{N}")
        cov = Image.new("L", (W, H))
        d = ImageDraw.Draw(cov)
        for i, s in enumerate(linhas):
            d.text((W / 2, y + h / 2 + (i - (len(linhas) - 1) / 2) * 22), s, 255, fonte, anchor="mm")
        sombra = np.asarray(cov.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(1)), np.float32)[..., None] / 255
        caixa = np.s_[max(y - 14, 0):y + h + 14, max(x - 24, 0):x + w + 24]
        yield *quando, caixa, np.asarray(cov, np.float32)[..., None] / 255, sombra


def limpa(q, caixa, preto=True):
    """Pinta de preto a caixa do texto nos cartões de fundo preto."""
    assert preto
    q[caixa] = 0


def troca_quadros(nome, saida, quadro):
    """Recodifica o filme: quadro(n, rgb) devolve o quadro novo, ou None para deixar como está."""
    filme = LIB / nome
    le = subprocess.Popen(["ffmpeg", "-v", "error", "-i", str(filme), "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE)
    grava = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-",
                              "-i", str(filme), "-map", "0:v", "-map", "1:a", "-c:v", "mpeg1video", "-q:v", "2", "-qmin", "1",
                              "-c:a", "copy", "-f", "mpeg", str(saida)], stdin=subprocess.PIPE)
    n, ok = 0, False
    try:
        while len(b := le.stdout.read(W * H * 3)) == W * H * 3:
            novo = quadro(n, np.frombuffer(b, np.uint8).reshape(H, W, 3))
            grava.stdin.write(b if novo is None else np.uint8(novo + .5).tobytes())
            n += 1
        grava.stdin.close()
        assert grava.wait(timeout=120) == 0 and le.wait(timeout=120) == 0 and n > 3000, n
        ok = True
        print(n, "quadros em", saida)
    finally:
        if not ok:
            for p in (le, grava):
                if p.poll() is None:
                    p.terminate()
                try:
                    p.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    p.kill()
        if le.stdout and not le.stdout.closed:
            le.stdout.close()
        if grava.stdin and not grava.stdin.closed:
            grava.stdin.close()


def borra(a, s):
    """Quase uma gaussiana de desvio s: três médias corridas em cada eixo (acumulador float64)."""
    r = max(1, round((np.sqrt(4 * s * s + 1) - 1) / 2))
    for eixo in (0, 1) * 3:
        p = np.cumsum(np.pad(a, [(r + 1, r) if i == eixo else (0, 0) for i in range(a.ndim)], "edge"), eixo, np.float64)
        n = a.shape[eixo]
        a = np.float32((p.take(range(2 * r + 1, 2 * r + 1 + n), eixo) - p.take(range(n), eixo)) / (2 * r + 1))
    return a


def enche(cor, peso, escalas=(1, 2, 4, 8, 16, 32)):
    """Média dos pontos conhecidos em volta (peso), da escala mais fina para a mais larga."""
    out, falta = np.zeros_like(cor), np.ones(peso.shape, np.float32)
    for s in escalas:
        n = borra(peso, s)
        m = borra(cor * peso[..., None], s) / np.maximum(n, 1e-6)[..., None]
        c = np.clip(n * 4, 0, 1) * falta
        out += m * c[..., None]
        falta -= c
    return out + m * falta[..., None]


def quadros(nome, a, z):
    b = subprocess.run(["ffmpeg", "-v", "error", "-i", str(LIB / nome), "-vf", f"trim=start_frame={a}:end_frame={z}", "-fps_mode", "passthrough",
                        "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE, check=True, timeout=120).stdout
    q = np.frombuffer(b, np.uint8).reshape(-1, H, W, 3)
    assert len(q) == z - a, (nome, a, z, len(q))
    return q


def _desloca(f1, f2, py0, py1, px0, px1):
    pa, pb = f1[py0:py1, px0:px1].astype(np.float32).mean(-1), f2[py0:py1, px0:px1].astype(np.float32).mean(-1)
    h, w = pa.shape
    win = np.outer(np.hanning(h), np.hanning(w)).astype(np.float32)
    pa, pb = (pa - pa.mean()) * win, (pb - pb.mean()) * win
    r = np.fft.rfft2(pb) * np.conj(np.fft.rfft2(pa))
    c = np.fft.irfft2(r / (np.abs(r) + 1e-6))
    iy, ix = np.unravel_index(np.argmax(c), c.shape)

    def sub(arr, idx, nn):
        l, m, rr = arr[(idx - 1) % nn], arr[idx], arr[(idx + 1) % nn]
        denom = l - 2 * m + rr
        d = 0.5 * (l - rr) / denom if abs(denom) > 1e-8 else 0.0
        v = idx + np.clip(d, -0.5, 0.5)
        return v - nn if v > nn / 2 else v
    return float(sub(c[:, ix], iy, h)), float(sub(c[iy, :], ix, w)), float(c[iy, ix])


def _amostra(img, yy, xx):
    h, w = img.shape[:2]
    valido = (yy >= 0) & (yy <= h - 1.001) & (xx >= 0) & (xx <= w - 1.001)
    yc, xc = np.clip(yy, 0, h - 1.001), np.clip(xx, 0, w - 1.001)
    y0i, x0i = yc.astype(np.int32), xc.astype(np.int32)
    fy, fx = (yc - y0i)[..., None], (xc - x0i)[..., None]
    out = (img[y0i, x0i] * (1 - fx) * (1 - fy) + img[y0i, x0i + 1] * fx * (1 - fy)
           + img[y0i + 1, x0i] * (1 - fx) * fy + img[y0i + 1, x0i + 1] * fx * fy)
    return out, valido


def _mascara_jp(qs, n_idx, z_idx, y0, y1, x0, x1):
    """Detecta só os traços parados do japonês e sua sombra escura, mantendo os vãos livres."""
    sub = qs[n_idx:z_idx:4, y0:y1, x0:x1].astype(np.float32)
    brilho = np.zeros((y1 - y0, x1 - x0), np.int32)
    hp = []
    for k in range(len(sub)):
        g = sub[k].mean(-1)
        hp.append(g - borra(g, 3.5))
        g8 = np.clip(g + 0.5, 0, 255).astype(np.uint8)
        aberto = np.asarray(Image.fromarray(g8).filter(ImageFilter.MinFilter(5)).filter(ImageFilter.MaxFilter(5)), np.float32)
        brilho += ((g - aberto) > 17) & (g > 88)
    hp_med = np.median(np.stack(hp, axis=0), axis=0)
    miolo = (brilho > len(sub) * 0.38) | (hp_med > 16.0)
    sombra = dilata(miolo, 3) & (hp_med < -12.0)
    borda = dilata(miolo, 2) & (hp_med > 9.0)
    furo = np.zeros((H, W), bool)
    furo[y0:y1, x0:x1] = dilata(miolo | sombra | borda, 1)
    return furo


def op1_limpos():
    """Para cada um dos 6 cartões sobre pintura do ED4OP1: devolve (surge, some, caixa_yx, furo, fundos_limpos).
    Reconstrói a pintura original atrás do texto parado a partir dos quadros vizinhos (com ajuste de iluminação Poisson
    e transição adaptativa onde há efeitos de luz independentes), sem borrão nem mancha de sombra antiga.
    """
    tudo = list(textos())
    escalas_op1 = (1, 3, 7, 15)
    for idx, (surge, nitido, some, caixa, _, _) in enumerate(tudo[:len(PLANOS_OP1)]):
        y0, y1 = caixa[0].start, caixa[0].stop
        x0, x1 = caixa[1].start, caixa[1].stop
        sa, sz = PLANOS_OP1[idx]
        s0, s1 = min(surge, sa), max(some, sz)
        qs = quadros("ED4OP1.avi", s0, s1)
        N = len(qs)
        furo = _mascara_jp(qs, nitido - s0, min(some, sz) - s0, y0, y1, x0, x1)
        furo_d = dilata(furo, 1)                         # evita vazamento bilinear de 1 px na borda das letras
        mask_box = furo[y0:y1, x0:x1]

        # 1) Estima movimento da pintura fora da caixa de texto
        amostra_fundo = None
        if idx < 5:
            ty0, ty1 = (16, min(y0 - 4, 140)) if y0 > 130 else (max(y1 + 4, 180), H - 16)
            ts = list(range(sa - s0, sz - s0, 6))
            if ts[-1] != sz - s0 - 1:
                ts.append(sz - s0 - 1)
            cy, cx = [0.0], [0.0]
            for k in range(len(ts) - 1):
                dy, dx, _ = _desloca(qs[ts[k]], qs[ts[k + 1]], ty0, ty1, 16, W - 16)
                cy.append(cy[-1] + dy)
                cx.append(cx[-1] + dx)
            ts_arr = np.array(ts, np.float64)
            vy, _ = np.polyfit(ts_arr, cy, 1)
            vx, _ = np.polyfit(ts_arr, cx, 1)
            pos_y = np.interp(np.arange(N), ts_arr, cy)
            pos_x = np.interp(np.arange(N), ts_arr, cx)
            for t in range(0, sa - s0):
                pos_y[t] = cy[0] + vy * (t - ts[0])
                pos_x[t] = cx[0] + vx * (t - ts[0])
            for t in range(sz - s0, N):
                pos_y[t] = cy[-1] + vy * (t - ts[-1])
                pos_x[t] = cx[-1] + vx * (t - ts[-1])

            ref_i = (nitido + some) // 2 - s0
            dy_all = pos_y - pos_y[ref_i]
            dx_all = pos_x - pos_x[ref_i]
            oy0 = int(np.floor(y0 - dy_all.max())) - 4
            oy1 = int(np.ceil(y1 - dy_all.min())) + 4
            ox0 = int(np.floor(x0 - dx_all.max())) - 4
            ox1 = int(np.ceil(x1 - dx_all.min())) + 4
            mh, mw = oy1 - oy0, ox1 - ox0
            m_yy, m_xx = np.mgrid[oy0:oy1, ox0:ox1].astype(np.float32)
            num = np.zeros((mh, mw, 3), np.float32)
            den = np.zeros((mh, mw), np.float32)
            for t in range(sa - s0, sz - s0, 3):
                ty, tx = m_yy + dy_all[t], m_xx + dx_all[t]
                val, inb = _amostra(qs[t].astype(np.float32), ty, tx)
                if t < (surge - s0 - 2) or t > (some - s0 + 2):
                    ok = inb
                else:
                    yi = np.clip(np.round(ty).astype(np.int32), 0, H - 1)
                    xi = np.clip(np.round(tx).astype(np.int32), 0, W - 1)
                    ok = inb & ~furo_d[yi, xi]
                if ok.any():
                    num += np.where(ok[..., None], val, 0.0)
                    den += ok.astype(np.float32)
            m_have = (den > 0.5).astype(np.float32)
            mosaico = np.where(m_have[..., None] > 0.5, num / np.maximum(den, 1.0)[..., None], 0.0)
            yy_b, xx_b = np.mgrid[y0:y1, x0:x1].astype(np.float32)

            def amostra_fundo(t):
                sy = yy_b - dy_all[t] - oy0
                sx = xx_b - dx_all[t] - ox0
                v, inb = _amostra(mosaico, sy, sx)
                w_m, _ = _amostra(m_have[..., None], sy, sx)
                w_m = w_m[..., 0]
                return np.where(w_m[..., None] > 1e-4, v / np.maximum(w_m, 1e-4)[..., None], 0.0), inb & (w_m > 0.99)
        else:
            patches = [(16, 108, 16, 190), (16, 108, 180, 364), (16, 108, 354, 528),
                       (212, 304, 16, 190), (212, 304, 180, 364), (212, 304, 354, 528)]
            linhas_fit = []
            for t in range(sa - s0, sz - s0 - 45, 30):
                dt = 40
                for py0, py1, px0, px1 in patches:
                    dy, dx, pico = _desloca(qs[t], qs[t + dt], py0, py1, px0, px1)
                    if pico > 0.04:
                        linhas_fit.append((0.5 * (py0 + py1), 0.5 * (px0 + px1), dy / dt, dx / dt))
            if len(linhas_fit) >= 4:
                arr = np.array(linhas_fit)
                ry, cy0 = np.polyfit(arr[:, 0], arr[:, 2], 1)
                rx, cx0 = np.polyfit(arr[:, 1], arr[:, 3], 1)
                if abs(ry) > 1e-9 and abs(rx) > 1e-9:
                    oy_f, ox_f = -cy0 / ry, -cx0 / rx
                    ref_i = (nitido + some) // 2 - s0
                    oy0, oy1 = max(0, y0 - 70), min(H, y1 + 70)
                    ox0, ox1 = max(0, x0 - 70), min(W, x1 + 70)
                    mh, mw = oy1 - oy0, ox1 - ox0
                    m_yy, m_xx = np.mgrid[oy0:oy1, ox0:ox1].astype(np.float32)
                    num = np.zeros((mh, mw, 3), np.float32)
                    den = np.zeros((mh, mw), np.float32)
                    for t in range(sa - s0, sz - s0, 3):
                        dt = t - ref_i
                        ty = (m_yy - oy_f) * np.exp(ry * dt) + oy_f
                        tx = (m_xx - ox_f) * np.exp(rx * dt) + ox_f
                        val, inb = _amostra(qs[t].astype(np.float32), ty, tx)
                        if t < (surge - s0 - 2) or t > (some - s0 + 2):
                            ok = inb
                        else:
                            yi = np.clip(np.round(ty).astype(np.int32), 0, H - 1)
                            xi = np.clip(np.round(tx).astype(np.int32), 0, W - 1)
                            ok = inb & ~furo[yi, xi]
                        if ok.any():
                            num += np.where(ok[..., None], val, 0.0)
                            den += ok.astype(np.float32)
                    m_have = (den > 0.5).astype(np.float32)
                    mosaico = np.where(m_have[..., None] > 0.5, num / np.maximum(den, 1.0)[..., None], 0.0)
                    yy_b, xx_b = np.mgrid[y0:y1, x0:x1].astype(np.float32)

                    def amostra_fundo(t):
                        dt = ref_i - t
                        sy = (yy_b - oy_f) * np.exp(ry * dt) + oy_f - oy0
                        sx = (xx_b - ox_f) * np.exp(rx * dt) + ox_f - ox0
                        v, inb = _amostra(mosaico, sy, sx)
                        w_m, _ = _amostra(m_have[..., None], sy, sx)
                        w_m = w_m[..., 0]
                        return np.where(w_m[..., None] > 0.5, v / np.maximum(w_m, 0.5)[..., None], 0.0), inb & (w_m > 0.5)

        # 3) Para cada quadro de surge..some, aplica Poisson + confiança adaptativa só na caixa
        alpha = borra(mask_box.astype(np.float32), 0.6)
        alpha = np.where(mask_box, 1.0, alpha)[..., None]
        peso_fora = (~mask_box).astype(np.float32)
        fundos = []
        for t in range(surge - s0, some - s0):
            orig = qs[t][y0:y1, x0:x1].astype(np.float32)
            espacial = enche(orig, peso_fora, escalas=escalas_op1)
            if amostra_fundo is not None:
                temp, have = amostra_fundo(t)
                conhecido = (~mask_box) & have
            else:
                conhecido = np.zeros_like(mask_box)
            if conhecido.sum() > 20:
                peso_c = conhecido.astype(np.float32)
                dif = np.where(conhecido[..., None], orig - temp, np.float32(0.0))
                dif_i = enche(dif, peso_c, escalas=escalas_op1)
                poisson = np.clip(temp + dif_i, 0, 255)
                err = np.where(conhecido, np.abs(orig - temp - dif_i).mean(-1), np.float32(0.0))
                err_i = enche(err[..., None], peso_c, escalas=escalas_op1)[..., 0]
                conf = borra(np.where(have, np.clip(1.0 - (err_i - 5.0) / 11.0, 0.0, 1.0), np.float32(0.0)), 1.5)[..., None]
                hibrido = poisson * conf + espacial * (1.0 - conf)
            else:
                hibrido = espacial
            limpo = np.clip(orig * (1.0 - alpha) + hibrido * alpha + 0.5, 0, 255).astype(np.uint8)
            fundos.append(limpo)
        yield surge, some, (y0, y1, x0, x1), furo, fundos


def op1(saida):
    tudo = list(textos())
    # Pré-calcula fundos limpos dos 6 cartões sobre pintura (os 4 últimos têm fundo preto)
    limpos = {}
    for idx, (surge, some, bbox, _, fundos) in enumerate(op1_limpos()):
        limpos[idx] = (surge, bbox, fundos)

    def quadro(t, orig):
        for idx, (a, nitido, z, caixa, cov, sombra) in enumerate(tudo):
            if a <= t < z:
                q = orig.copy()
                if a >= PRETO:
                    limpa(q, caixa, True)
                else:
                    s0, (y0, y1, x0, x1), fundos = limpos[idx]
                    q[y0:y1, x0:x1] = fundos[t - s0]
                forca = min(1, (t - a) / (nitido - a), (z - t) / 24)
                out = q * (1 - sombra * forca * .7)
                return out + (245 - out) * cov * forca
    troca_quadros("ED4OP1.avi", saida, quadro)


def op2(saida, versao):
    """O logotipo aparece em cartão branco de 18,7 s a 22,7 s; o anel e o pássaro do original passam por cima dele."""
    ref = subprocess.run(["ffmpeg", "-v", "error", "-ss", "20.5", "-i", str(LIB / "ED4OP2.avi"), "-frames:v", "1", "-f", "rawvideo",
                          "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE, check=True, timeout=60).stdout
    ref = np.frombuffer(ref, np.uint8).reshape(H, W, 3).astype(np.float32)
    miolo = (ref[..., 0] - ref[..., 1] > 60)
    miolo[212:] = False
    # a cor vem das letras japonesas, borrada para o brilho delas não virar manchas nas latinas
    cor = np.asarray(Image.fromarray(np.uint8(espalha(ref, miolo))).filter(ImageFilter.GaussianBlur(9)), np.float32)
    x0, y0, x1, y1 = 40, 40, 504, 212
    cov = np.zeros((H, W), np.float32)
    cov[y0:y1, x0:x1] = letras(JOGOS["ed4"][0], x1 - x0, y1 - y0, VERSOES["ABC".index(versao)])
    sombra = np.asarray(Image.fromarray(np.uint8(np.roll(cov, (7, 7), (0, 1)) * 255)).filter(ImageFilter.GaussianBlur(4)), np.float32)
    cov = cov[..., None]
    logo = 250 * (1 - sombra[..., None] / 255 * .55)
    logo = logo * (1 - cov) + cor * cov
    sub = np.s_[216:262, 167:425]                        # o subtítulo latino, copiado do original
    legenda = np.where((np.ptp(ref[sub], axis=-1) < 40)[..., None], ref[sub], 250)

    def quadro(n, orig):
        t = n / FPS
        if 18.6 <= t < 22.8:
            forca = min(1, (t - 18.6) / .9, (22.8 - t) / .6)
            out = 250 + (logo - 250) * forca
            out[sub] += (legenda - 250) * min(forca, max(0, (t - 19.4) / .5))
            if t < 20.8:
                return out
            # o anel e o pássaro são cinzentos e largos; o que sobra das letras japonesas (sombra, contorno) fica junto do
            # vermelho ou é fino, e sai na abertura de 9 pontos
            o = orig.astype(np.float32)
            vermelho = dilata(o[..., 0] - o[..., 1] > 30, 6)
            cinza = (np.ptp(o, axis=-1) < 60) & (o.min(-1) > 45) & (o.max(-1) < 238) & ~vermelho
            novo = np.asarray(Image.fromarray(np.uint8(cinza) * 255).filter(ImageFilter.MinFilter(9)).filter(ImageFilter.MaxFilter(11))) > 0
            novo &= (o.max(-1) < 244)
            novo[sub] = False
            m = Image.fromarray(np.uint8(novo) * 255)
            m = np.asarray(m.filter(ImageFilter.GaussianBlur(1)), np.float32)[..., None] / 255
            return out * (1 - m) + np.minimum(out, o) * m
    troca_quadros("ED4OP2.avi", saida, quadro)


def teste():
    """Confere textos de ED4OP1 sem '--' literal e alinhamento com QUANDO."""
    with (ROOT / "traducao" / "ed4" / "imagens.tsv").open(encoding="utf-8") as f:
        rows = [r for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE) if r["imagem"].startswith("LIB/ED4OP1")]
    assert len(rows) == len(QUANDO)
    for r in rows:
        s = r["inglês"].replace("--", "\u2014")
        assert "--" not in s, s
    itens = list(textos())
    assert len(itens) == len(QUANDO)
    print(f"desenha_filme ok ({len(itens)} cartões)")


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        teste()
    elif sys.argv[2:]:
        op2(Path(sys.argv[1]), sys.argv[2].upper())
    else:
        op1(Path(sys.argv[1]))
