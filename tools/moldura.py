"""Molduras dos jogos em 16:9 e 4K: o Nano Banana 3 redesenha em alta a moldura inteira e a continua para os lados; o JaNai leva o resultado a 3840x2160.

python -X utf8 tools/moldura.py [nome ...]  ->  work/molduras/<nome>_bruta.png (1344x756, como veio do gerador) e <nome>.png (3840x2160; o 4:3 do jogo ocupa 2880 pontos a partir do 480).
Usa a chamada e a trava de cota da fila das pinturas, sem mexer na fila. Já existe a bruta: só refaz o acabamento; para gerar de novo, tirar a bruta da pasta.
O JaNai roda no Python do projeto Seal (SEAL), que já tem o torch; o programa se chama de novo por ele."""
import subprocess
import sys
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
          "ed5_titulo": "it erased parts of the central area. Keep them exactly where they are in the input: the thin metal bar that runs along the very top edge of the central area, and the dark vertical stone pillars with their thin grey metal rails behind the ivy at its left and right sides."}


def entrada(nome):
    jogo, arte, _ = MOLDURAS[nome]
    return rodar.suave(rodar.abre(ARTE / f"Legend of Heroes {jogo}/originais/interface/{arte}.png"), L, H).convert("RGB")


def bruta(nome):
    arq = SAI / f"{nome}_bruta.png"
    if arq.exists():
        return ""
    espera, motivo = rodar.cota()
    if espera:
        return f"{nome}: sem cota ({motivo})"
    tela = Image.new("RGB", (W, H), rodar.MAG)
    tela.paste(entrada(nome), (X, 0))
    im, erro = rodar.chama(tela, PEDIDO.format(tema=MOLDURAS[nome][2], recado="\nIMPORTANT, a previous attempt got this wrong: " + RECADO[nome] if nome in RECADO else ""))
    if im is None:
        return f"{nome}: não veio: {erro[-300:]}"
    im.save(arq)
    return ""


def acaba(nome):
    """a moldura inteira do gerador, no lugar do original; tudo da mesma mão, então não há emenda. A cor já vem certa (medido: até 12 de 255 de diferença, sombras um pouco mais fechadas), não acertar por cima"""
    a = np.asarray(Image.open(SAI / f"{nome}_bruta.png").convert("RGB").resize((W, H), Image.LANCZOS), float)
    o = np.asarray(entrada(nome), float)
    dy, dx = rodar.desvio(o, a[:, X:X + L])
    fora = a[:, np.r_[0:X, X + L:W]]
    magenta = ((fora[..., 0] > 190) & (fora[..., 1] < 90) & (fora[..., 2] > 190)).mean()
    a = np.roll(np.pad(a, ((8, 8), (8, 8), (0, 0)), "edge"), (dy, dx), (0, 1))[8:-8, 8:-8]
    a[:, X:X + L][(o.max(2) < 6) & (a[:, X:X + L].max(2) < 24)] = 0      # onde o jogo aparece: preto puro
    print(f"{nome}: desvio {dy},{dx}, magenta {magenta:.1%}", flush=True)
    return a.round().astype("uint8")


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
        a = np.pad(acaba(nome), ((32, 32 + -H % 256), (32, 32 + -W % 256), (0, 0)), "reflect")
        g = np.zeros((a.shape[0] * 4, a.shape[1] * 4, 3), "uint8")
        for y in range(0, a.shape[0] - 64, 256):
            for x in range(0, a.shape[1] - 64, 256):
                t = torch.from_numpy(a[y:y + 320, x:x + 320].copy()).cuda().permute(2, 0, 1)[None].to(torch.bfloat16) / 255
                with torch.inference_mode():
                    r = rede(t)[0].float()
                assert torch.isfinite(r).all(), "o modelo devolveu valores inválidos"
                g[y * 4 + 128:y * 4 + 1152, x * 4 + 128:x * 4 + 1152] = (r.clamp(0, 1) * 255).round().byte().permute(1, 2, 0).cpu().numpy()[128:-128, 128:-128]
        Image.fromarray(g[128:128 + H * 4, 128:128 + W * 4]).resize((3840, 2160), Image.LANCZOS).save(SAI / f"{nome}.png")
        print(f"{nome}: pronta", flush=True)


if __name__ == "__main__":
    SAI.mkdir(parents=True, exist_ok=True)
    if sys.argv[1:2] == ["--amplia"]:
        amplia(sys.argv[2:])
    else:
        nomes = sys.argv[1:] or list(MOLDURAS)
        with ThreadPoolExecutor(3) as p:
            erros = [e for e in p.map(bruta, nomes) if e]
        if erros:
            sys.exit("\n".join(erros))
        sys.exit(subprocess.run([SEAL / "venv/Scripts/python.exe", "-B", "-X", "utf8", __file__, "--amplia", *nomes]).returncode)
