"""Molduras dos jogos em 4K: o Nano Banana 3 redesenha em alta a moldura inteira e a continua para os lados, até 32:9; o JaNai amplia o resultado.

python -X utf8 tools/moldura.py [nome ...]  ->  work/molduras/<nome>_bruta.png (1344x756, como veio do gerador) e <nome>.png (7680x2160; o 4:3 do jogo ocupa 2880 pontos no meio). Depois: tools/arte.py.
Usa a chamada e a trava de cota da fila das pinturas, sem mexer na fila. Já existe a bruta: só refaz o acabamento; para gerar de novo, tirar a bruta da pasta.
O JaNai roda no Python do projeto Seal (SEAL), que já tem o torch; o programa se chama de novo por ele."""
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

RAIZ = Path(__file__).resolve().parent.parent
ARTE = Path("C:/src/Arte 2D para upscale")
SAI = RAIZ / "work/molduras"
SEAL = Path("C:/src/Seal - Travelers of Destiny Project/work/arte")   # só leitura
sys.path.insert(0, str(ARTE / "_gemini"))
import rodar

DENTRO = (1152, 736)                                # a moldura de dentro da abertura do V, de 360x230, na tela do gerador
W, H, X, L = 1344, 756, 168, 1008                    # tela 16:9; o 4:3 do jogo ocupa L pontos a partir de X
MOLDURAS = {
    "ed3_mapa": ("III", "DT15_0000", "carved bronze and stone relief: thin twisting branches with small leaves over a dark recess, flat ribbons and scrollwork"),
    "ed4_mapa": ("IV", "SYSTEM_0000", "carved bronze relief over dark green enamel: interlaced bands, scrollwork, feathers and flowing cloth, with thin gilded rails"),
    "ed5_mapa": ("V", "DT09_0017", "blue enamelled wrought-iron scrollwork, green ivy vines, a dark carved stone wall, and grey draped silk along the bottom"),
    "ed5_titulo": ("V", "DT09_0016", "dark carved stone wall with a huge worn magic wheel, green ivy vines, and white draped silk along the bottom"),
    "ed5_abertura1": ("V", "DT07_s1_frm_m", "pale blue silk curtains, a violin and ivy vines in cold light"),
    "ed5_abertura2": ("V", "DT07_s2_frm_m", "sunlit pale blue-white plaster wall with leaf shadows, climbing ivy, white lilies, small blue flowers, twisting woody vines and round carved wooden garden ornaments"),
}
PEDIDO = """Edit the attached picture. Output aspect ratio 16:9, highest resolution available. The central area is the painted ornamental frame of an old fantasy RPG screen; the solid magenta bars at the left and right are empty.
Task: continue the ornamental frame outwards over both magenta bars, up to the edges of the picture, as if the original artist had painted a wider frame.
- The material and motifs are: {tema}. Use only these. Every line, branch, band, fold and shadow that touches the magenta must run on into the new area without a break.
- Same hand, same scale of detail, same colors, light and contrast as the frame. Crisp, no pixels, dithering, noise or blur.
- The central area is a soft, low-resolution scan: redraw it as crisp as the new areas, with every shape, letter and color in exactly the same position and scale. Add nothing and erase nothing. Solid black areas inside it are where the game is shown: keep them solid black.
- Replace 100% of the magenta. No black bars, no new border line, no visible seam where the bars began.
- Do not repeat what is already in the center: no second statue, person, face, creature, medallion, instrument, panel or window. No text, letters or logo in the new areas.{recado}"""
# o que a tentativa anterior errou
RECADO = {"ed5_abertura2": "the old edges were visible: a straight vertical strip or post ran along them, and the wall outside was bluer and darker than inside. What is cut at the old edges is a round carved wooden "
          "garden ornament, like a big fan-shaped wheel: its hub is a carved ring at the upper left corner and again at the lower right corner of the central area, and thin curved wooden spokes fan out"
          " from the hub. COMPLETE both wheels in the new areas: the ring closes into its full round shape and more curved spokes, of the same bark-textured wood, fan outwards to the left (upper left "
          "wheel) and to the right (lower right wheel), wrapped in the same ivy, white lilies and small blue flowers. No square trellis or lattice. The plaster wall is ONE continuous sunlit surface: on"
          " the right side the new wall is the same nearly white, warm-lit tone and the same grain as the wall just inside the old edge; on the left the same pale tone and leaf shadows. At the old "
          "edges there must be NO vertical line, post, strip, wall corner or change of wall color: spokes, leaves, wall texture and soft leaf shadows cross them freely.",
          "ed5_titulo": "it erased parts of the central area. Keep them exactly where they are in the input: the thin metal bar that runs along the very top edge of the central area, and the dark vertical stone pillars with their thin grey metal rails behind the ivy at its left and right sides.",
          "ed5_abertura1_dir": "it painted a second violin with its bow in the new area. The new area must contain ONLY the blue draped cloth, with a few ivy vines: no violin, no bow, no instrument, no table, no object of any kind.",
          "ed5_titulo_esq": "it repeated the round knotted folds of the cloth, which then looked like a face or a skull. In the new area the white cloth falls in long, plain, soft diagonal folds: no holes, no knots, no round folds."}


# outras peças: a coluna da batalha do III (o resto dela é a moldura do mapa) e a moldura de dentro na abertura do V
COLUNA, FAIXA = (528, 37, 640, 364), (1176, 57, 1264, 548)     # onde a batalha difere do mapa, em pontos do jogo; e o vizinho dela, no lado novo, a repintar
BATALHA = """Edit the attached picture. Output aspect ratio 16:9, highest resolution available. It is the ornamental frame of an old fantasy RPG screen. Two things to do; everything else stays exactly as it is, in the same position, scale, colors and crispness:
- The solid magenta area at the right is empty: continue the carved ornament around it over the magenta, so that branches, leaves, ribbons and bands run on without a break. Same hand, scale of detail, colors and light. No statue, person or face.
- The tall column of eight dark empty slots with a bronze border, left of the magenta, is a soft low-resolution scan: redraw it as crisp as the rest, with every slot, line and edge in exactly the same position and scale. The slots stay plain dark and empty.
- Replace 100% of the magenta. Solid black areas stay solid black. No text, letters or logo added."""
RESTAURA = """Edit the attached picture. Output aspect ratio 16:9, highest resolution available. It is a soft, low-resolution scan of a crisp ornamental picture frame from an old fantasy RPG, on black.
Task: redraw the frame as the crisp original artwork, with every curl, line and color in exactly the same position and scale. Add nothing and erase nothing. The inside and the outside stay solid pure black. No pixels, noise or blur. No text."""
ROZE = """Edit the attached picture. Output aspect ratio 16:9, highest resolution available. It is a detail of a painted game screen: a gilded medallion with a dark red center where the words ROSE and PISCA are written.
Change ONE letter: the word ROSE becomes ROZE. The S turns into a Z of the same font, size, metal color, shading and shadow, exactly in its place. Everything else stays exactly as it is: position, scale, shapes, colors."""
DETALHE = (888, 504, 1336, 756)                      # em volta do mostrador de dinheiro do IV, na tela do gerador
LETRA = (1105, 621, 1122, 645)                       # o S
LARGA = """Edit the attached picture. Output aspect ratio 16:9, highest resolution available. It is one side of the painted ornamental frame of an old fantasy RPG screen; the solid magenta half at the {lado} is empty.
Task: continue the ornament over all the magenta, up to the edges of the picture, as if the original artist had painted a much wider frame.
- The material and motifs are: {tema}. Use only these. Every line, branch, band, fold and shadow that touches the magenta must run on into the new area without a break.
- Same hand, same scale of detail, same colors, light and contrast. Away from the frame the ornament gets calmer and simpler, never empty.
- The painted half stays exactly as it is: same position, scale, shapes and colors. Solid black areas stay solid black.
- Replace 100% of the magenta. No black bars, no border line, no visible seam where the magenta began.
- Do not repeat what is already there: no second statue, person, face, creature, wing, medallion, instrument, panel or window. No text, letters or logo."""
MEIA = W // 2                                        # o que cada lado ganha além do 16:9: 32:9 no total
PARTES = {"ed3_batalha": "ed3_batalha", "ed4_mapa": "ed4_roze"}      # peças que partem de outra já pronta
TODAS = [*MOLDURAS, "ed3_batalha", "ed5_abertura1_dentro"]
LADOS = {"esq": "left", "dir": "right"}


def original(jogo, arte, w, h):
    return rodar.suave(rodar.abre(ARTE / f"Legend of Heroes {jogo}/originais/interface/{arte}.png"), w, h).convert("RGB")


def entrada(nome):
    return original(*MOLDURAS[nome][:2], L, H)


def le(nome):
    return Image.open(SAI / f"{nome}_bruta.png").convert("RGB").resize((W, H), Image.LANCZOS)


def recado(nome):
    return "\nIMPORTANT, a previous attempt got this wrong: " + RECADO[nome] if nome in RECADO else ""


def pede(nome, tela, pedido, de=None):
    """'' se a bruta já existe ou veio agora; senão, o motivo. de: a peça de que esta parte; mais nova que esta, esta é refeita"""
    arq = SAI / f"{nome}_bruta.png"
    if arq.exists() and (not de or arq.stat().st_mtime > (SAI / f"{de}_bruta.png").stat().st_mtime):
        return ""
    espera, motivo = rodar.cota()
    if espera:
        return f"{nome}: sem cota ({motivo})"
    for _ in range(8):                               # nenhum dos dois gasta geração: "missing field" é um defeito de um plugin ao abrir, e 503 é o servidor cheio
        im, erro = rodar.chama(tela, pedido)
        if im is not None or ("missing field" not in erro and "503" not in erro):
            break
        time.sleep(60 if "503" in erro else 0)
    if im is None:
        return f"{nome}: não veio: {erro[-300:]}"
    im.save(arq)
    return ""


def bruta(nome):
    tela = Image.new("RGB", (W, H), rodar.MAG)
    if nome == "ed5_abertura1_dentro":
        tela.paste(0, (0, 0, W, H))
        tela.paste(original("V", "DT07_s1_frm_s", *DENTRO), ((W - DENTRO[0]) // 2, (H - DENTRO[1]) // 2))
        return pede(nome, tela, RESTAURA)
    if nome == "ed4_roze":
        return pede(nome, le("ed4_mapa").crop(DETALHE).resize((W, H), Image.LANCZOS), ROZE, "ed4_mapa")
    if nome == "ed3_batalha":
        k = L / 640
        x0, y0, x1, y1 = (round(v * k) for v in COLUNA)
        tela = le("ed3_mapa")
        tela.paste(rodar.MAG, FAIXA)
        tela.paste(original("III", "DT15_0001", L, H).crop((x0, y0, x1, y1)), (X + x0, y0))
        return pede(nome, tela, BATALHA, "ed3_mapa")
    tela.paste(entrada(nome), (X, 0))
    return pede(nome, tela, PEDIDO.format(tema=MOLDURAS[nome][2], recado=recado(nome)))


def larga(nome, lado):
    """a continuação para monitor mais largo que 16:9: meia tela da moldura pronta, meia por pintar"""
    tela = Image.new("RGB", (W, H), rodar.MAG)
    esq = lado == "esq"
    tela.paste(le(nome).crop((0, 0, MEIA, H) if esq else (MEIA, 0, W, H)), (MEIA if esq else 0, 0))
    return pede(f"{nome}_{lado}", tela, LARGA.format(lado=LADOS[lado], tema=MOLDURAS[nome][2]) + recado(f"{nome}_{lado}"), nome)


def rampa(n):
    t = (np.arange(n) + .5) / n
    return (t * t * (3 - 2 * t))[None, :, None]


def acaba(nome):
    """a moldura inteira do gerador, no lugar do original; tudo da mesma mão, então não há emenda. A cor já vem certa (medido: até 12 de 255 de diferença, sombras um pouco mais fechadas), não acertar por cima"""
    if nome == "ed5_abertura1_dentro":
        a = np.asarray(le(nome))
        y, x = (H - DENTRO[1]) // 2, (W - DENTRO[0]) // 2
        a = a[y:y + DENTRO[1], x:x + DENTRO[0]].copy()
        o = np.asarray(original("V", "DT07_s1_frm_s", *DENTRO), float)
        print(f"{nome}: desvio {rodar.desvio(o, a.astype(float))}", flush=True)
        a[(o.max(2) < 6) & (a.max(2) < 24)] = 0
        return a
    base = "ed3_mapa" if nome == "ed3_batalha" else nome
    a, o = np.asarray(le(base), float), np.asarray(entrada(base), float)
    fora = a[:, np.r_[0:X, X + L:W]]
    magenta = ((fora[..., 0] > 190) & (fora[..., 1] < 90) & (fora[..., 2] > 190)).mean()
    desvio = rodar.desvio(o, a[:, X:X + L])
    assert tuple(desvio) == (0, 0), (nome, desvio)     # nunca aconteceu; se vier, gerar de novo
    a = a.copy()
    a[:, X:X + L][(o.max(2) < 6) & (a[:, X:X + L].max(2) < 24)] = 0      # onde o jogo aparece: preto puro
    if nome == "ed4_mapa":                           # o jogo em inglês escreve ROZE (traducao/ed4/imagens.tsv); do detalhe só sai a letra
        x0, y0, x1, y1 = DETALHE
        b = np.zeros((H, W, 3))
        b[y0:y1, x0:x1] = np.asarray(le("ed4_roze").resize((x1 - x0, y1 - y0), Image.LANCZOS), float)
        m = np.zeros((H, W))
        m[LETRA[1]:LETRA[3], LETRA[0]:LETRA[2]] = 1
        m = rodar.borra(m, 1)[..., None]
        a = a * (1 - m) + b * m
    if nome == "ed3_batalha":                        # só a coluna e o vizinho dela saem da peça nova: o resto não pode mexer na troca de tela
        b = np.asarray(le(nome), float)
        m = np.zeros((H, W))
        m[COLUNA[1] * L // 640 - 2:FAIXA[3] + 24, X + COLUNA[0] * L // 640 + 4:FAIXA[2] + 24] = 1
        m = rodar.borra(m, 5)[..., None]
        a = a * (1 - m) + b * m
    lados = []
    for lado in LADOS:                               # no 16:9 vale a de sempre; a passagem para a continuação é nos 48 pontos de fora
        g = np.asarray(le(f"{base}_{lado}"), float)
        esq = lado == "esq"
        junto = np.s_[:, MEIA:MEIA + 48] if esq else np.s_[:, MEIA - 48:MEIA]
        beira = np.s_[:, :48] if esq else np.s_[:, -48:]
        r = rampa(48) if esq else rampa(48)[:, ::-1]
        lados.append(g[:, :MEIA] if esq else g[:, MEIA:])
        a[beira] = a[beira] * r + g[junto] * (1 - r)
        magenta = max(magenta, ((lados[-1][..., 0] > 190) & (lados[-1][..., 1] < 90) & (lados[-1][..., 2] > 190)).mean())
    print(f"{nome}: desvio {desvio}, magenta {magenta:.1%}", flush=True)
    return np.concatenate([lados[0], a, lados[1]], 1).clip(0, 255).round().astype("uint8")


def amplia(nomes):
    """4x por pedaços de 256 com 32 de folga; roda no Python do Seal"""
    import zipfile
    import torch
    from safetensors.torch import load
    from spandrel import ModelLoader
    with zipfile.ZipFile(SEAL / "modelos/janai/IllustrationJaNai_V3denoise.zip") as z:
        rede = ModelLoader().load_from_state_dict(load(z.read(next(n for n in z.namelist() if n.startswith("4x_") and "_DAT2_" in n))))
    rede = rede.cuda().eval().to(torch.bfloat16)
    for nome in nomes:
        a = acaba(nome)
        h, w = a.shape[:2]
        a = np.pad(a, ((32, 32 + -h % 256), (32, 32 + -w % 256), (0, 0)), "reflect")
        g = np.zeros((a.shape[0] * 4, a.shape[1] * 4, 3), "uint8")
        for y in range(0, a.shape[0] - 64, 256):
            for x in range(0, a.shape[1] - 64, 256):
                t = torch.from_numpy(a[y:y + 320, x:x + 320].copy()).cuda().permute(2, 0, 1)[None].to(torch.bfloat16) / 255
                with torch.inference_mode():
                    r = rede(t)[0].float()
                assert torch.isfinite(r).all(), "o modelo devolveu valores inválidos"
                g[y * 4 + 128:y * 4 + 1152, x * 4 + 128:x * 4 + 1152] = (r.clamp(0, 1) * 255).round().byte().permute(1, 2, 0).cpu().numpy()[128:-128, 128:-128]
        k = 2160 / H if h == H else 230 * 4.5 / h    # 4,5 pontos para cada um do jogo, em todas
        Image.fromarray(g[128:128 + h * 4, 128:128 + w * 4]).resize((round(w * k), round(h * k)), Image.LANCZOS).save(SAI / f"{nome}.png")
        print(f"{nome}: pronta", flush=True)


if __name__ == "__main__":
    SAI.mkdir(parents=True, exist_ok=True)
    if sys.argv[1:2] == ["--amplia"]:
        amplia(sys.argv[2:])
    else:
        nomes = sys.argv[1:] or TODAS
        with ThreadPoolExecutor(3) as p:             # a batalha parte da do mapa pronta, e a continuação para os lados, da de 16:9
            erros = [e for e in p.map(bruta, [n for n in nomes if n != "ed3_batalha"]) if e]
            erros = erros or [e for e in [bruta(PARTES[n]) for n in nomes if n in PARTES] + list(p.map(lambda v: larga(*v), [(n, q) for n in MOLDURAS if n in nomes for q in LADOS])) if e]
        if erros:
            sys.exit("\n".join(erros))
        sys.exit(subprocess.run([SEAL / "venv/Scripts/python.exe", "-B", "-X", "utf8", __file__, "--amplia", *nomes]).returncode)
