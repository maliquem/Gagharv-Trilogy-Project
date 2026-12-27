# Pinturas ampliadas (III, IV e V)
- Serve para: saber como a arte em alta resolução entra nos três jogos e como acrescentar a que ainda falta.
- Estado (2026-12-27): 117 pinturas nos jogos (III 62, IV 5, V 50), com as molduras, opção "Paintings" no menu do mod. Do Gemini, nos jogos do D: e no instalador de lá: 34 no III e 27 no V (OK dela, 2026-12-25 e 26). As outras são do JaNai. O Gemini terminou a fila.
- Próximo passo: conferir a abertura do III e do V dentro do jogo (lista em `C:/src/ENTREGA_DOS_JOGOS.md`); depois, as laterais pintadas da V `DT07_sc03_03` (seção 1), com o OK dela.
- Não vistas dentro do jogo: V `DT07_sc03_03` e as duas últimas (III `DT13_0828`, V `DT07_sc02c4`; antes e depois em `work/entrega/pinturas_ultimas_2.jpg`); III `DT14_0444` não tem atalho. O V `DT07_sc03_04_a` chegou e fica fora: cena em movimento.

## 1. Acrescentar ou trocar arte
- Pôr o PNG em `C:/src/Arte 2D para upscale/Legend of Heroes <III|IV|V>/ampliadas/`, com o mesmo caminho e nome que tem em `ampliadas_janai/`. O que está em `ampliadas/` vale mais.
- `python -X utf8 tools/arte.py ed3` (ou `ed4`, `ed5`; sem nome, os três). Precisa de `work/teste/<jogo>` montado por `tools/junta.py`: a comparação é com a arte já em inglês. Leva até 1 min por jogo.
- O programa grava `work/arte/<jogo>/GAGART.DAT` (fora do git) e copia para `work/teste/<jogo>`. `--folhas` grava também o PNG de cada arte com letra, para olhar.
- Arte longe da imagem do jogo (trocada, torta ou de outra proporção): ele diz qual, sai com erro e o `GAGART.DAT` de antes fica. Olhar a arte antes de afrouxar o limite.
- Arte com laterais novas (V `DT07_sc00_ggv` e `DT07_sc03_03`): vem em 16:9 com o original no meio. O programa recorta o meio pelo `onde` de `_gemini/fila.json` (`tools/arte.py::centro`). Arte que veio só com a parte pintada (V `DT09_0021`): `centro` a põe no lugar pela `caixa` da mesma fila, e o resto fica transparente. As laterais do jogo continuam pretas.
- Laterais pintadas, não começado: mostrar os lados do Gemini na `DT07_sc03_03` (a `DT07_sc00_ggv` tem defeito, seção 4). Recado da coordenadora, 2026-12-25: ela escolheu "Mostrar as pintadas (Recomendado)" só nessas telas, e depois pediu para, por ora, só atualizar as texturas. Confirmar com ela antes de mexer. Próximo passo: guardar os lados no `GAGART.DAT` (`arte.py::centro` hoje os corta) e desenhá-los fora do 4:3 em `presenter.cpp`, com o mesmo escurecer do meio (paleta, `art.cpp`). Provar em 16:9 e 21:9 a entrada, a saída e o escurecimento. Custo não medido; mexe no desenho de todas as telas do III, IV e V.
- Para o jogo de quem já instalou: refazer o instalador e atualizar por ele (`docs/RETOMADA.md`, seção 2).

## 2. Como funciona
- Nada muda no jogo nem nos dados dele. A DLL procura as pinturas em cada quadro de 640x480 e desenha a cópia grande só nos pontos que ainda são os da pintura (`runtime/common/art.cpp`, `presenter.cpp::PSArt`).
- Letra, janela, ponteiro e personagem por cima ficam como o jogo desenhou.
- Escurecer e clarear: a cópia acompanha a paleta do momento (III e V). No IV não há paleta: durante o clarear aparece a original, e a grande entra quando o brilho está cheio.
- Cor que o jogo muda sozinha, em poucos pontos (estrelas que piscam na abertura do III): esses pontos ficam os do jogo (`art.cpp::colors_of`, `alone`). Se forem mais de 1% da pintura, é a tela inteira clareando, e vale a conta do conjunto.
- Sem `GAGART.DAT`, ou com um de outra versão, o jogo roda como antes e a linha do menu some. Com ele cortado no meio, a linha fica, as pinturas são as originais e `gagharv_runtime.log` diz "the file is not good".
- Opção: `large_art` em `[screen]` do `gagharv_runtime.ini`. Perfil Original desliga; Recommended e Maximum ligam.

## 2.1 Molduras em volta do jogo
- Entram no `GAGART.DAT` como pinturas (`tools/arte.py::MOLDURAS`), com o campo `frame` = 1. A cópia grande tem 7680x2160: o 4:3 no meio e o resto para os lados, até 32:9.
- A DLL lê só o miolo que cabe na janela (16:9 no mínimo; lê de novo se a janela alarga), antes de precisar, e não esquece: do mapa para a batalha os lados não podem piscar (`art.cpp::search`). Com os lados desligados, lê só o 4:3, e só da moldura que aparecer.
- Lados: `presenter.cpp::draw`, da mesma cópia, com a cor do momento. Com a TV antiga, passam por ela junto com a imagem.
- Miolo em alta segue `large_art`; lados seguem `screen_sides=art`. Um funciona sem o outro.
- Batalha do III (`DT15_0001`): a folha tem peças no lugar da janela (`PAINEIS`) e "HP", "Lv" e "VP" escritos nela; esses pontos são do jogo.
- Mapa do IV: o jogo em inglês escreve ROZE; a letra foi refeita (`moldura.py::ROZE`).
- Fazer de novo: `python -X utf8 tools/moldura.py [nome]`, depois `tools/arte.py`. Um pedaço recusado: tirar a `_bruta.png` dele de `work/molduras`; as peças que partem dele (lados, batalha, ROZE) são refeitas sozinhas, se o programa rodar sem nome.

## 3. A letra em inglês
- Nunca é ampliada: apaga-se o nome original na cópia grande e o inglês é escrito no tamanho final (`tools/arte.py::com_letras`), com o traço de `tools/desenha_logo.py` e `tools/desenha_mapa.py`.
- Nomes de mapa que não mudaram são desenho da Falcom e ficam os da pintura ampliada.

## 4. Fora, com o motivo
- V `DT07_s2c00000`, `DT07_sc01a`, `DT07_sc01_ttl_a`, `DT07_sc01_ttl_b`, `DT07_sc03_04_a`, `DT07_sc03_04_b`: cenas em movimento com um só quadro ampliado; em alta piscariam (`FORA`, em `tools/arte.py`). Entram se todos os quadros forem ampliados.
- V `DT09_0031`: chefe da última batalha. É boneco em pixel, e o jogo desenha partes por cima: ficava um remendo de dois estilos.
- V `DT09_0042`: o jogo não mostra esta tela, e a moldura dela é a do mapa, `DT09_0017`.
- Do Gemini, valendo a do JaNai (`VALE_A_ANTIGA`): III `DT14_0102`, que veio menor e mais borrada, V `DT07_scrl01`, com contorno verde e roxo na árvore, e V `DT07_scrl02`, com traço a tinta no morro do fundo, que no original é desfocado; V `DT07_sc00_ggv` (as duas versões, a de 2026-12-25 12:12 e a corrigida das 22:25), com paredão na sombra lisa e corte reto em cima e embaixo, e o jogo só mostra o meio; V `DT07_sc00_ar1`, com contorno e pedras na figura desfocada. O programa diz quais recusou. Se vierem melhores, tirar da lista.
- Do Gemini, com a beira do JaNai (`BEIRA`): III `DT13_1037` (moldura preta), `DT13_0496` e `DT13_0573` (narrações: a beira se desfaz no fundo, e a do Gemini cortava reto).
- Entraram com detalhe que o original não tem, à vista dela nas folhas: V `DT07_sc01b` (rocha na sombra lisa), III `DT13_0984` (nuvens na área rosa), `DT13_0763` (tijolos no fundo desfocado), `DT13_0921` e `DT13_0596`, V `DT07_sc03_03` (desfoque virou traço). A que ela recusar vai para `VALE_A_ANTIGA`.
- Cenário, personagens, ícones e interface: ficam em pixel (decisão dela).

## 4.1 Particularidades do V (`tools/arte.py`)
- DT09: a arte foi exportada com vermelho e azul trocados. A montagem destroca (`trocado`); vale também para as que vierem do Gemini.
- O título mostra a DT09/16, sem o logotipo. Entra a moldura `ed5_titulo`; a DT09/41 ampliada saiu.
- `SOMA`: o jogo soma 192 a cada ponto do título, da moldura do mapa e do mapa de fundo dos fins de capítulo.
- `MINIMO`: o título só entra com 60% à vista, porque pedaços dele estão na moldura do mapa.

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
