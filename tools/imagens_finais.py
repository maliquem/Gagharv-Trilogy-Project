"""Gera todas as imagens finais dos três jogos (narração e títulos, mapas e painéis, logotipos) para o gravador.
Uso: python -X utf8 tools/imagens_finais.py NARRACAO.ttf PAINEL.ttf A|B|C [--saida PASTA]
     sem --saida grava em traducao/<jogo>/imagens/; com ela, em PASTA/<jogo>/imagens/ (prova antes de escolher a fonte).
As faixas de capítulo do ed3 e as frases deitadas do ed5 não passam por PNG: o insert.py de cada jogo as desenha, com a narração
guardada em traducao/escolha.json (só escrito sem --saida).
"""
import argparse
import json
import sys
from pathlib import Path

from PIL import ImageFont

import desenha
import desenha_creditos
import desenha_logo
import desenha_mapa

JOGOS = ("ed3", "ed4", "ed5")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("narracao")
    ap.add_argument("painel")
    ap.add_argument("logo", choices=["A", "B", "C"], type=str.upper)
    ap.add_argument("--saida", type=Path, default=desenha.ROOT / "traducao")
    a = ap.parse_args()
    for f in (a.narracao, a.painel):
        ImageFont.truetype(f, 12)                        # fonte errada: falha já, e não depois de meia hora
    if a.saida == desenha.ROOT / "traducao":             # a escolha vale também para o que não passa por PNG (inserção, vídeos)
        caminho = lambda f: str(Path(f).resolve()) if Path(f).is_file() else f
        (a.saida / "escolha.json").write_text(json.dumps({"narracao": caminho(a.narracao), "painel": caminho(a.painel), "logo": a.logo},
                                                         ensure_ascii=False), encoding="utf-8")
    pasta = lambda jogo: a.saida / jogo / "imagens"
    ruins = []                                           # o que não coube ou não saiu: junta tudo e sai com erro no fim
    for jogo in JOGOS:
        ruins += [f"{n} bloco {b}: {motivo}" for n, b, motivo in desenha.roda(jogo, a.narracao, pasta(jogo))[1]
                  if not (n.startswith("ED4OP1") and motivo.startswith("não há gravação"))]    # vídeo: é do desenha_filme.py
    desenha_creditos.grava(pasta, a.narracao)
    desenha_mapa.FONTE = dict.fromkeys(JOGOS, a.painel)
    ruins += desenha_mapa.main(pasta)
    desenha_logo.grava(a.logo, pasta)                    # por último: os logotipos partem do original e valem sobre o resto
    for jogo in JOGOS:                                   # o gravador recusa nome que não conhece
        mod = desenha.modulo(jogo)
        nomes = {p.stem for p in pasta(jogo).glob("*.png")}
        sobra = sorted(nomes - set(mod.LISTA | getattr(mod, "EXTRAS", {})))
        print(jogo, len(nomes), "PNGs em", pasta(jogo), "| nomes que o gravador recusa:", ", ".join(sobra) or "nenhum")
    if ruins:
        sys.exit("\n".join([f"{len(ruins)} falhas:", *ruins]))


if __name__ == "__main__":
    main()
