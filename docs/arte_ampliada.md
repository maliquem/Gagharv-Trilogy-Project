# Pinturas ampliadas (III, IV e V)
- Serve para: saber como a arte em alta resolução entra nos três jogos e como acrescentar a que ainda falta.
- Estado (2026-12-25): 110 pinturas nos jogos (III 60, IV 4, V 46), opção "Paintings" no menu do mod. Do Gemini, nos jogos do D: e no instalador: 14 no III e 21 no V. Na cópia de teste (`work/teste`), à espera do OK dela: 33 no III e 26 no V. As outras são do JaNai.
- Próximo passo: OK dela para a segunda leva (`work/entrega/pinturas_III_2.jpg` e `pinturas_V_2.jpg`); depois, `docs/RETOMADA.md`, seção 2, passos 5 e 6.
- Faltam do Gemini (cota volta em 2026-12-26, 02:46): III `DT13_0828` e V `DT07_sc02c4`; o V `DT07_sc03_04_a` não entra, é cena em movimento. Quando chegarem em `ampliadas/`, na raiz do projeto: `node C:/src/agy-toolkit/modules/recomp-lab/bin/fila-exec.mjs --peso 1 --nome arte --tipo Teste -- python -X utf8 tools/arte.py ed3 ed5`. Tem de dizer 34 do Gemini no III e 27 no V, sem avisos. Olhar cada uma no jogo antes de aceitar: a medida não vê corte na beira.

## 1. Acrescentar ou trocar arte
- Pôr o PNG em `C:/src/Arte 2D para upscale/Legend of Heroes <III|IV|V>/ampliadas/`, com o mesmo caminho e nome que tem em `ampliadas_janai/`. O que está em `ampliadas/` vale mais.
- `python -X utf8 tools/arte.py ed3` (ou `ed4`, `ed5`; sem nome, os três). Precisa de `work/teste/<jogo>` montado por `tools/junta.py`: a comparação é com a arte já em inglês. Leva até 1 min por jogo.
- O programa grava `work/arte/<jogo>/GAGART.DAT` (fora do git) e copia para `work/teste/<jogo>`. `--folhas` grava também o PNG de cada arte com letra, para olhar.
- Arte longe da imagem do jogo (trocada, torta ou de outra proporção): ele diz qual, sai com erro e o `GAGART.DAT` de antes fica. Olhar a arte antes de afrouxar o limite.
- Arte com laterais novas (V `DT07_sc00_ggv` e `DT07_sc03_03`): vem em 16:9 com o original no meio. O programa recorta o meio pelo `onde` de `_gemini/fila.json` (`tools/arte.py::centro`). Arte que veio só com a parte pintada (V `DT09_0021`): `centro` a põe no lugar pela `caixa` da mesma fila, e o resto fica transparente. As laterais do jogo continuam pretas, decisão dela.
- Para o jogo de quem já instalou: refazer o instalador e atualizar por ele (`docs/RETOMADA.md`, seção 2).

## 2. Como funciona
- Nada muda no jogo nem nos dados dele. A DLL procura as pinturas em cada quadro de 640x480 e desenha a cópia grande só nos pontos que ainda são os da pintura (`runtime/common/art.cpp`, `presenter.cpp::PSArt`).
- Letra, janela, ponteiro e personagem por cima ficam como o jogo desenhou.
- Escurecer e clarear: a cópia acompanha a paleta do momento (III e V). No IV não há paleta: durante o clarear aparece a original, e a grande entra quando o brilho está cheio.
- Cor que o jogo muda sozinha, em poucos pontos (estrelas que piscam na abertura do III): esses pontos ficam os do jogo (`art.cpp::colors_of`, `alone`). Se forem mais de 1% da pintura, é a tela inteira clareando, e vale a conta do conjunto.
- Sem `GAGART.DAT`, ou com um de outra versão, o jogo roda como antes e a linha do menu some. Com ele cortado no meio, a linha fica, as pinturas são as originais e `gagharv_runtime.log` diz "the file is not good".
- Opção: `large_art` em `[screen]` do `gagharv_runtime.ini`. Perfil Original desliga; Recommended e Maximum ligam.

## 3. A letra em inglês
- Nunca é ampliada: apaga-se o nome original na cópia grande e o inglês é escrito no tamanho final (`tools/arte.py::com_letras`), com o traço de `tools/desenha_logo.py` e `tools/desenha_mapa.py`.
- Nomes de mapa que não mudaram são desenho da Falcom e ficam os da pintura ampliada.

## 4. Fora, com o motivo
- V `DT07_s2c00000`, `DT07_sc01a`, `DT07_sc01_ttl_a`, `DT07_sc01_ttl_b`, `DT07_sc03_04_a`, `DT07_sc03_04_b`: cenas em movimento com um só quadro ampliado; em alta piscariam (`FORA`, em `tools/arte.py`). Entram se todos os quadros forem ampliados.
- V `DT09_0031`: chefe da última batalha. É boneco em pixel, e o jogo desenha partes por cima: ficava um remendo de dois estilos.
- V `DT09_0042`: o jogo não mostra esta tela, e a moldura dela é a do jogo inteiro, que fica em pixel.
- Do Gemini, valendo a do JaNai (`VALE_A_ANTIGA`): III `DT14_0102`, que veio menor e mais borrada, V `DT07_scrl01`, com contorno verde e roxo na árvore, e V `DT07_scrl02`, com traço a tinta no morro do fundo, que no original é desfocado; V `DT07_sc00_ggv` (as duas versões, a de 2026-12-25 12:12 e a corrigida das 22:25), com paredão na sombra lisa e corte reto em cima e embaixo, e o jogo só mostra o meio; V `DT07_sc00_ar1`, com contorno e pedras na figura desfocada. O programa diz quais recusou.
- Do Gemini, com a beira do JaNai (`BEIRA`): III `DT13_1037` (moldura preta), `DT13_0496` e `DT13_0573` (narrações: a beira se desfaz no fundo, e a do Gemini cortava reto). Se vierem melhores, tirar da lista.
- III `DT13_1037` (`BEIRA`): o Gemini pintou por cima da moldura preta; a beira é a do JaNai.
- Cenário, personagens, ícones e interface: ficam em pixel (decisão dela).

## 4.1 Particularidades do V (`tools/arte.py`)
- DT09: a arte foi exportada com vermelho e azul trocados. A montagem destroca (`trocado`); vale também para as que vierem do Gemini.
- `IRMA`: o título mostra a DT09/16, sem o logotipo. A DT09/41 ampliada entra no lugar, com o logotipo apagado.
- `SOMA`: o jogo soma 192 a cada ponto do título e do mapa de fundo dos fins de capítulo.
- `MINIMO`: o título só entra com 60% à vista, porque pedaços dele estão na moldura do jogo.

## 5. Medido (2026-12-24)
- Pontos iguais em bloco (`art.cpp::together`): pintura parada 0,94 ou mais; cena que ondula 0,7 ou menos; limite 0,9.
- Visto na tela em 1920x1080: III abertura, fim, mapa-múndi e mapas de fim de capítulo; IV título, mapa-múndi e as cenas do fim (mapas 313 a 326); V título, abertura, fins de capítulo e fim. Em 3840x2160: títulos do IV e do V, parte da abertura do III e do V.
- Menu do mod com a linha nova: 640x480, 1280x720, 1920x1080 e 3840x2160, nos três, sem corte nem sobreposição.
- Faixa escura atrás de "The Legend of Heroes III" quando a luz azul passa: é do jogo, igual com a opção desligada.
- Não visto na tela (o atalho de teste não chega lá): III `DT14_0444` e `DT14_0556`; IV `SYSTEM_0041` e `EFFECT_0048`; V `DT09_0010`. Se uma não casar, aparece a original.
- Desempenho: não medido.

## 6. Descartado
- Trocar a arte dentro do jogo: os três desenham em 640x480 com paleta fixa.
- Reconhecer pelo nome do arquivo: o jogo descomprime e recorta antes de desenhar.
