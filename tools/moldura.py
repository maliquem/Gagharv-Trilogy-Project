"""Laterais das molduras: o Nano Banana 3 continua para os lados a moldura pintada que cada jogo já tem.

python -X utf8 tools/moldura.py [nome ...]  ->  work/molduras/<nome>_bruta.png (como veio) e <nome>.png (16:9, com o original no meio).
Usa a chamada e a trava de cota da fila das pinturas, sem mexer na fila. Já existe a bruta: só refaz o acabamento; para gerar de novo, tirar a bruta da pasta."""
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

RAIZ = Path(__file__).resolve().parent.parent
ARTE = Path("C:/src/Arte 2D para upscale")
SAI = RAIZ / "work/molduras"
sys.path.insert(0, str(ARTE / "_gemini"))
import rodar

W, H, X, L = 1344, 756, 168, 1008                    # tela 16:9; o 4:3 do jogo ocupa L pontos a partir de X
MOLDURAS = {
    "ed3_mapa": ("III", "DT15_0000", "carved bronze and stone relief: thin twisting branches with small leaves over a dark recess, flat ribbons and scrollwork"),
    "ed4_mapa": ("IV", "SYSTEM_0000", "carved bronze relief over dark green enamel: interlaced bands, scrollwork, feathers and flowing cloth, with thin gilded rails"),
    "ed5_mapa": ("V", "DT09_0017", "blue enamelled wrought-iron scrollwork, green ivy vines, a dark carved stone wall, and grey draped silk along the bottom"),
    "ed5_titulo": ("V", "DT09_0016", "dark carved stone wall with a huge worn magic wheel, green ivy vines, and white draped silk along the bottom"),
    "ed5_abertura1": ("V", "DT07_s1_frm_m", "pale blue silk curtains, a violin and ivy vines in cold light"),
    "ed5_abertura2": ("V", "DT07_s2_frm_m", "sunlit pale plaster wall with leaf shadows, white lilies, small blue flowers and climbing vines"),
}
PEDIDO = """Edit the attached picture. Output aspect ratio 16:9, highest resolution available. The central area is the painted ornamental frame of an old fantasy RPG screen; the solid magenta bars at the left and right are empty.
Task: continue the ornamental frame outwards over both magenta bars, up to the edges of the picture, as if the original artist had painted a wider frame.
- The material and motifs are: {tema}. Use only these. Every line, branch, band, fold and shadow that touches the magenta must run on into the new area without a break.
- Same hand, same scale of detail, same colors, light and contrast as the frame. Crisp, no pixels, dithering, noise or blur.
- The central area stays exactly as it is: same position, scale, shapes and colors. Solid black areas inside it are where the game is shown: keep them solid black.
- Replace 100% of the magenta. No black bars, no new border line, no visible seam where the bars began.
- Do not repeat what is already in the center: no second statue, person, face, creature, medallion, instrument, panel or window. No text, letters or logo in the new areas.{recado}"""
# o que a tentativa anterior errou
RECADO = {"ed5_abertura2": "no loose wooden planks, posts, boards or sharp pointed sticks near the old edges, and no stone ledges. The woody vines at the lower corners grow outwards and end in leaves; "
          "the rest of the new area is only the pale plaster wall with soft leaf shadows, a few white lilies and small blue flowers."}


def entrada(nome):
    jogo, arte, _ = MOLDURAS[nome]
    return rodar.suave(rodar.abre(ARTE / f"Legend of Heroes {jogo}/originais/interface/{arte}.png"), L, H).convert("RGB")


def faz(nome):
    bruta = SAI / f"{nome}_bruta.png"
    meio = entrada(nome)
    if not bruta.exists():
        espera, motivo = rodar.cota()
        if espera:
            return f"{nome}: sem cota ({motivo})"
        tela = Image.new("RGB", (W, H), rodar.MAG)
        tela.paste(meio, (X, 0))
        im, erro = rodar.chama(tela, PEDIDO.format(tema=MOLDURAS[nome][2], recado="\nIMPORTANT, a previous attempt got this wrong: " + RECADO[nome] if nome in RECADO else ""))
        if im is None:
            return f"{nome}: não veio: {erro[-300:]}"
        im.save(bruta)
    im = Image.open(bruta).convert("RGB")
    tam = im.size
    a = np.asarray(im.resize((W, H), Image.LANCZOS), float)
    o = np.asarray(meio, float)
    dy, dx = rodar.desvio(o, a[:, X:X + L])
    fora = a[:, np.r_[0:X, X + L:W]]
    magenta = ((fora[..., 0] > 190) & (fora[..., 1] < 90) & (fora[..., 2] > 190)).mean()
    a = np.roll(np.pad(a, ((8, 8), (8, 8), (0, 0)), "edge"), (dy, dx), (0, 1))[8:-8, 8:-8]
    # o gerador repinta o meio num tom um pouco diferente: a luz do lado inteiro acompanha a do original, e a da beira se desfaz em 70 pontos. Quase não clareia: branco estoura e ganha cor
    g = a[:, X:X + L].copy()
    perto = (1 - np.arange(X) / 70).clip(0, 1)
    perto = (perto * perto * (3 - 2 * perto))[None, :, None]
    for beira, junto, lado, peso in ((np.s_[:, :40], np.s_[:, X - 6:X], np.s_[:, :X], perto[:, ::-1]), (np.s_[:, -40:], np.s_[:, X + L:X + L + 6], np.s_[:, X + L:], perto)):
        cor = o[beira].mean((0, 1)) / g[beira].mean((0, 1))
        a[lado] *= cor.mean().clip(.85, 1.03)
        ponta = o[:, :6] if peso[0, -1, 0] else o[:, -6:]
        luz = [rodar.borra(np.repeat(v.mean((1, 2))[:, None], 3, 1), 12)[:, 1] + 6 for v in (ponta, a[junto])]
        a[lado] *= 1 + ((luz[0] / luz[1]).clip(.35, 1.03)[:, None, None] - 1) * peso
    a = a.clip(0, 255)
    # degrau na emenda: a coluna de fora contra a da beira do original
    degrau = [np.abs(a[:, f:f + 3].mean(1) - o[:, d:d + 3].mean(1)).mean() for f, d in ((X - 3, 0), (X + L, L - 3))]
    a[:, X:X + L] = o
    Image.fromarray(a.clip(0, 255).astype("uint8")).save(SAI / f"{nome}.png")
    return f"{nome}: {tam}, desvio {dy},{dx}, magenta {magenta:.1%}, degrau {degrau[0]:.0f} e {degrau[1]:.0f}"


if __name__ == "__main__":
    SAI.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(3) as p:
        for linha in p.map(faz, sys.argv[1:] or MOLDURAS):
            print(linha, flush=True)
