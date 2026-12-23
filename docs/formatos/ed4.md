# ED4: 英雄伝説IV 朱紅い雫 (Windows, 2007), motor ED4_XP

**Estado (2026-12-22):** extração e reinserção prontas e testadas no jogo aberto (abertura, moradores, menus, loja, casa, batalha, gravar e carregar). Provas a, b e c passaram.
**Próximo passo:** (1) encurtar os nomes do glossário que passam do limite (seção "Limites"); (2) traduzir os lotes; (3) ver em foto o que falta (fim da seção "Visto no jogo"); (4) redesenhar as imagens de `ed4_imagens.tsv` e o filme ED4OP1.

## Ferramentas
- `tools/ed4/extract.py`: grava as cenas e o manifesto (~20 s).
- `tools/ed4/insert.py TEXTOS.json SAIDA`: regrava os pacotes e os programas; recusa saída dentro de `work/game`.
- `tools/ed4/insert.py --check`: provas a e b, mais o teste de quebra e página (`check_pages`).
- `tools/ed4/letras.txt`: desenho dos sinais que faltam nas fontes prontas; `insert.py` grava no SYSTEM.
- `tools/ed4/sobra.py`: prova c (4 processos, ~40 s).
- `tools/ed4/script.py ARQ.bin`: lista as instruções de um roteiro.
- `tools/ed4/images.py PACOTE ENTRADA SAIDA.png`: decodifica imagens. Não há reinserção de imagem.

## Contagem (linhas / letras japonesas)
- dialogo 24.595 / 552.626; cutscene 1.316 / 27.029; livro 191 / 15.968; item 819 / 16.045
- habilidade 378 / 5.955; ui 712 / 4.194; mapa 141 / 3.805; nome 456 / 2.156
- sistema 69 / 1.082; monstro 123 / 574; batalha 47 / 521
- missao e credito: nenhuma linha. Os créditos são imagem (EFFECT 44).

## Provas
- a) Sem mudança: 7 arquivos byte a byte iguais (SCENARIO, SYSTEM, BATTLE, ED4_XP, ED4_ENV, DXWDEV, MIDIDEV).
- b) Texto maior: 42.029 leituras iguais, todo comando na mesma posição, 39.529 comandos 05, 600 páginas a mais, 1.663 ponteiros de tabela.
- b) Teste negativo: um salto estragado de propósito foi acusado.
- c) Sobra: 122 trechos, todos ruído binário ou nota de desenvolvimento (lista em "Fora da extração").

## Pacotes
- `LB DAT`: ver `tools/lbdat.py`. Entrada vazia pode ter posição 0 ou a da próxima; `insert.py` preserva.
- Número de recurso no jogo: `0xPNNN`. P: 0 COMMON, 1 SYSTEM, 2 BATTLE, 3 MAP, 4 SCENARIO, 5 CHR, 6 EFFECT, 7 SE.
- Carga em 0x4A12D0, descompressão em 0x4A2C50, bloco de 0x10000 bytes. Memória de cena: 24 MB (0x4A0F40).

## Onde está o texto
- SCENARIO: todas as entradas são roteiro. SYSTEM 36: menu de teste. SYSTEM 40: livros. BATTLE 361: uma fala.
- SYSTEM 32: 173 itens importantes de 28 bytes, ponteiros em +24 e +26.
- SYSTEM 33: 274 magias e golpes de 46 bytes, ponteiros em +42 e +44.
- SYSTEM 34: 85 lugares de 24 bytes, nome fixo de 16 bytes em +6, descrição em +22.
- SYSTEM 43: 336 itens de 34 bytes a partir de +2, ponteiros em +30 e +32.
- BATTLE 366: 6 táticas de 54 bytes, ponteiros em +50 e +52.
- Nome de lutador: +0x19C de cada ficha de 430 bytes, campo de 18. BATTLE 3: 14 do grupo, 868 bytes cada.
- Exe e DLLs: ED4_XP, ED4_ENV, DXWDEV e MIDIDEV têm texto. SCPEXT não tem japonês.

## Ordem e nome das cenas
- Nome: `<grupo>_<entrada>_<código do mapa>_<parte>`, dividido em até 40 linhas.
- Grupo 0: abertura (OP). 1: história. 2: código com 7ª letra `5`, fase mais avançada. 3: final (EP). 9: mapas de teste (TS, VS e menu).
- A prova da ordem é o menu de teste SYSTEM 36, que liga capítulo a mapa: アヴィン旅立ち 50, フィルディン 2, ディナーケンの館 13, ボルン 15, ギア 25, バロア 30, セータ 33, 真実の島 40, キト 46, ガーデンヒル 99, ギア鉱山 105, カナピア 131, ウルト 146, ブリザック 163, 封印の地 272, pós-créditos 307.
- Dentro de um grupo a ordem é a da entrada no pacote, não a da história. Ordem exata por evento: não descoberta.

## Etiquetas
- `{N}` 01 quebra de linha. `{Cn}` 02 n cor da paleta (0x4DB4F8). `{Kn}` 03 n cor direta. `{P}` 04 letra 16. `{G}` 05 letra 24.
- `{NUM}` 06 número com ロゼ. `{ITEMn}` 07 nome de item. `{QUEM}` 08 nome de membro do grupo. `{MAGIA}` 09 nome de magia.

## Máquina de roteiro
- Tabela em 0x4DB130, 144 comandos (0x00 a 0x8F). Laço em 0x4686E0. Expressões em 0x468A80 e 0x468F00.
- Tamanhos e tipos de argumento: `ARGS` em `script.py`, lidos do exe. Saltos: u16 desde o começo do arquivo.
- Cabeçalho da cena: +0x0E atores (16 bytes), +0x12 eventos (14), +0x16 nomes, +0x18 saídas (8), +0x1C partes (26).
- 00 fim; 01 se; 02 vai para; 03 escolha por valor; 04 chama; 0A troca de mapa; 1E menu.
- 42 abre caixa; 43 fecha; 44 fala; 45 limpa nome e cursor; 46 espera tecla; 48 limpa caixa; 49 nome de quem fala.
- 74 página de livro; 85 texto por membro do grupo. 37 n lê a marca n; 35 n lê a variável n.
- Nunca usados no original: 05 06 07 08 10 1C 63 7F 80. Função dos comandos não citados: não descoberta.

## Texto traduzido e o comando 05
- Regra: nenhum comando do roteiro muda de posição, porque o save guarda posições (seção "Save").
- No lugar de cada comando com texto novo fica `05 u24` e zeros até o tamanho original. O u24 é a posição na seção `.ptbr` do exe.
- Lá está o comando original com o texto novo, seguido de `02` para o comando seguinte. O código do 05 fica na mesma seção.
- O exe e a pasta LIB são sempre da mesma montagem. Misturar versões mostra texto errado ou trava.
- Página extra de fala: `46 48 44`, igual ao original (espera o botão, limpa, mesmo falante). Página extra de livro: `75`.
- Tabelas do SYSTEM e BATTLE continuam com o texto na própria entrada (limite de 64 KB por entrada).

## Save
- 0x4930A0 grava o número da cena, a parte, a pilha do roteiro e, por ator, base, posição e pilha do roteiro. Não grava o roteiro.
- Por isso, mudar a posição de um comando fazia o save antigo travar.
- Save do original abre na tradução; save de uma tradução abre em outra com textos de outro tamanho, e também no original (visto).
- O cabeçalho do save lê nome de lugar começado por algarismo como número e trava (0x4975CF). `insert.py` recusa.
- SAVE, LOAD e EXIT ficam apagados durante fala e menu: não se grava no meio de uma página.
- Carregar primeiro um save do começo e depois outro deixa Magic, Equipment e Battle apagados. O original faz igual (visto); não é da tradução.

## Letra
- Tamanhos sem fonte pronta, por GDI: `CreateFontA` em 0x4265E0, ＭＳ 明朝 (0x4DA7B0), altura = tamanho, largura = metade, 8 a 32 pontos.
- Conjunto 0x80 (Shift-JIS) em 0x426612. Peso 700 a partir de 20 pontos. Desenho sem suavização, 1 bit por ponto (0x4267A0).
- Largura fixa: ASCII metade, japonês inteira.
- Avanço no diálogo: 0x480BB4, 0x480BD2, 0x480C0F. Na interface: 0x4808C5 a 0x480904.
- Teste do 1º byte de letra dupla: 0x480BC4 e 0x4808D1. Acento exige trocar o conjunto e esse teste; não feito.
- Fontes prontas no SYSTEM, ASCII 0x20 a 0x7F: entrada 45 = 12 pontos, 50 = 14, 46 = 16.
- 12: nomes e números do equipamento e data do save. 14: descrições, nome do lugar no menu e título de capítulo. 16: falas, menus, listas e o resto.
- No original faltavam sinais nas três. Todos os que faltavam foram desenhados em `letras.txt`.
- A largura do texto sai de uma função só, `width` em `insert.py`. Com letra proporcional, trocar só ela.

## Caixas
- O motor só quebra linha no `{N}`. `insert.py` quebra entre palavras e abre outra página quando passa da caixa.
- `{N}` escrito por quem traduz fica (poema, canção, lista). Troca de página em fim de frase quando dá.
- Diálogo: 480 pontos (60 letras), 3 linhas com nome e 4 sem nome.
- Narração que começa na segunda linha no original continua assim.
- Livro: 368 pontos (46 letras), 14 linhas; medido no código, não visto na tela.
- Opção de menu: uma linha de até 58 letras; `insert.py` recalcula a largura da moldura.
- Janela de escolha (comando 1E): abre sobre o mapa, no alto ou no meio; das 187, a mais baixa acaba no ponto 284 de 480 e a caixa da fala começa no 368, então nunca cobre a fala (`insert.py --check`, item c; visto em 1920x1080 e 640x480).
- Largura da janela de escolha: no japonês é a do texto, sem folga; a tradução leva uma letra a mais, porque "Yes" em Sitka encostava na moldura do cursor.
- Texto por pessoa do grupo (comando 85): uma página, até 255 bytes.
- Falante no original tem `{C2}` (dourado). Quem traduz mantém a etiqueta; sem ela o nome sai branco.

## Limites
- Ficam em `traducao/ed4/limites.json` [letras, linhas], na regra de `Jogo.limite`. `insert.py` recusa o que passa.
- `caixa=` na nota da extração escolhe um limite próprio (golpe, tática e textos do exe).
- Nome do grupo: 14, vizinho no painel de baixo (visto).
- Nome de lugar: 15 bytes, campo fixo. Não pode começar por algarismo.
- Monstro: 17 bytes, campo fixo; 17 cabem no painel de batalha (visto).
- Item: 18, preço de três algarismos na loja com barra (visto) e lista do menu.
- Magia: 22, número de MP na lista do menu (visto).
- Descrição de item: 36 letras, 3 linhas. De magia: 36 letras, 2 linhas, porque a primeira é do cabeçalho (visto).
- Rótulo de atributo: 7. `insert.py` completa com espaços, porque o número vem colado (visto).
- Tática: 22 (visto). Descrição de tática: 50, estimado, não visto.
- Golpe, descrição de lugar e títulos de capítulo e parte: do código e do original, não vistos na tela.
- Item, membro e magia dentro de uma fala: espaço de 32 bytes, até 31.
- Descrição montada de efeito: espaço de 123 bytes; por isso alvo 6, elemento 4, efeito 61 e efeito sem poder 47.
- Aviso de inimigo: espaço de 100 bytes, até 31.
- Vitória: linha de 70 bytes, linha até 29 e título até 35. Subida de nível: linha de 50 bytes, título até 26.
- Moldura de lugar: espaço de 32 bytes. Dinheiro: 100 bytes. Lista de som do ED4_ENV: 14.
- Mensagens de erro de DXWDEV e MIDIDEV: espaço de 260 bytes.
- Glossário acima do limite: itens 64 (os volumes "Sword Emperor Zamza", "Ravin the Gale" e "Ravin the Wolf", e nomes de 19 a 25 letras).
- Glossário acima do limite, lugares 12: Benequia Convent, House in the Woods, Baloa Silver Mine, Durga's Sanctuary, Space-Time Labyrinth, Shrine of Nephthys, Old Holy City Road, Outskirts of Urt, Road of Farewell, College of Magic, Shrine of Scotia, Abandoned Torcas Road.
- Glossário acima do limite, monstros 3: Soul Governing Life, Right Hand Governing Might, Cure-All Hermit Crab.
- Glossário acima do limite, magias 2: Sword Saint: Wind God Slash, Sword Saint: Blade Gale Flash. Elemento: Water (5, cabem 4).

## Visto no jogo
- Fotos em `work/teste/fotos/ed4_v2_*.png`, feitas com textos de teste, não com a tradução final.
- Não visto: livro aberto, faixa com nome de golpe, janela de subida de nível, descrição de lugar, título de capítulo.

## Roteiros, modos e mundo comum
- Há um roteiro só. Nenhum segundo roteiro ou modo de história foi encontrado.
- "モードを選択してください" (0x4DA774) sai na tela de arquivo (0x425220), junto de "データがありません". "Modo" é a escolha Save, Load, Erase ou Exit (visto).
- "モードの切り替えはできません" (0x4D97C8) parece ser a troca janela/tela cheia; não confirmado.
- アヴィン: 4.915 falas, protagonista. マイル: 1.702 falas. ルカ: 156 falas, 30 cenas (mais em TN24000 e TN24005).
- ミッシェル: 203 falas, 16 cenas (EV03000, TN54000, CV14006, EV05100).
- トーマス: citado em 58 linhas; nenhuma fala leva esse nome no comando 49. プラネトス: 63 linhas (EV03000, TN54000, TN55005).
- ガガーブ: 53 linhas. ティラスイール: 7 linhas. エル・フィルディン: 105 linhas.
- ヴェルトルーナ: só na imagem dos créditos. 大蛇の背骨: não aparece em texto nem em imagem vista.
- EFFECT 44 traz a cronologia oficial da trilogia, do B.G. 0 ao 992, com ed5 em 943 e ed3 em 992. Usar para `nomes.tsv`. O jogo repete parte dela em texto (ano 703).

## Imagens
- Inteira: u32 largura, u32 altura, RGB555, alfa opcional de 0 a 32 (0x45F450).
- Peça de boneco (COMMON, CHR, BATTLE, EFFECT, SYSTEM): 832 bytes por 16x16. Cada linha: u32 mais 16 pontos RGB555; depois 256 bytes de alfa 0 a 255 (0x41C370).
- Peça de mapa: 772 bytes: u32, 512 de RGB555, 256 de alfa.
- Animação (EFFECT 33, 37, 51, 52, 53): por quadro, u32 n, n peças, 640 índices u16 (FFFF = igual ao quadro anterior). Fim FFFFFFFF.
- Texto em imagem de 512 de largura: a metade esquerda vem primeiro, a direita depois. Os PNG em `work/img/ed4/` já estão juntos.
- Folhas de todas as imagens decodificadas foram vistas, a maioria em 50% a 75% do tamanho; letra miúda pode ter escapado.
- As narrações e títulos de parte (CHR 544, 645, 660, 808, 809, 810) não existem como texto.
- Menus, título e mapa-múndi (SYSTEM 6) já são em letras latinas; o mapa usa grafias próprias (Phildin, Bornn, Guia, Valkd).
- Não decodificado: EFFECT 21 a 32, 47, 64 e 70 (parecem coordenadas) e as tabelas de 256 a 1.024 bytes.
- Regravar: PNG com o nome de `work/img/ed4` em `traducao/ed4/imagens/`; `tools/junta.py ed4` grava junto do texto. Prova: `python -X utf8 -I tools/ed4/insert.py --check`.
- Cor de 15 bits (RGB555): o resto é arredondado, com aviso. Alfa: 0–32 nas imagens inteiras, 0–255 nas peças; imagem sem alfa fica opaca.
- Mesmo tamanho do PNG exportado (CHR em duas metades lado a lado; EFFECT 17 é só o trecho 256x90).
- Entrada volta comprimida (`lbdat.squeeze`), até 30% maior que a original; EFFECT 44 (créditos) com 1,2 MB não foi visto no jogo.

### Logotipos (onde aparecem)
Gerar: `tools/desenha_logo.py A|B|C` e `tools/desenha_filme.py saida.avi A|B|C` (ED4OP2).

| Lugar | Tamanho | Animação | No desenhador |
|---|---|---|---|
| SYSTEM/4 | 640x480 | tela de título, subtítulo latino por baixo | logotipo; subtítulo fica |
| EFFECT/44 | 640x4800 (folha) | topo dos créditos | logotipo |
| ED4OP2.avi | 544x320, 18,6 s a 22,8 s | surge no branco; anel e pássaro passam por cima na saída | cartão refeito; anel e pássaro do original recompostos por cima (`desenha_filme.py`, `op2`) |
| ED4OP1.avi | 544x320 | sem logotipo (10 textos, abaixo) | |
| LOGO.avi | 200x200 | marca da Falcom, em latim | não muda |
| `ED4_XP.EXE` (ícone) | 32x32 | "EDIV" em latim | não muda |

## Filmes
- `LOGO.avi`, `ED4OP1.avi`, `ED4OP2.avi`: MPEG-1 com som MP2 44,1 kHz, 30 quadros/s (o cabeçalho diz 60), apesar da extensão.
- LOGO 200x200, 5 s. OP1 544x320, 170 s: 10 textos queimados (no TSV). OP2 544x320, 123 s: só o logotipo.
- Fala ou canto nos filmes: não verificado (som não foi ouvido). OP1 e OP2 tocam em sequência (0x42A2E5).

## Janelas da narração (CHR 544, 645, 660, 808, 809, 810)

- CHR 645 (epílogo) é opaca no original: caixa preta por linha, com degraus, igual no japonês (alfa 255 em todas as peças da tabela 695). Só some em fundo preto; na cena 268 de teste a caixa aparece e não é defeito. Carregada (vaga 0x34, tabela na 0x14) pelas cenas 61, 62, 313, 327 (lista da parte) e 307 (evento, comando 0x83 em 0x161A). Conferido no jogo na cena real 313 (2026-12-23, texto 2, ao lado do japonês); o texto 1 não apareceu nessa rodada.
- O script (cena 268) não tem largura por linha: `3C ator 04 quadro` (`60 ator campo expressão` no desmonte) liga 8 atores a 8 quadros por meia linha; campos 0 e 1 = posição (x 33, 37, ... 61).
- A largura vem da tabela de quadros, outra entrada do CHR: 544→554, 645→695, 660→710, 808→818, 809→819, 810→820.
- Tabela: 8 u16 por quadro (2 colunas de 4 peças, de baixo para cima; FFFF = peça não desenhada). Narração: 16 quadros por linha (8 da metade esquerda, 8 da direita), 32 pontos de alto. 660: títulos de 48 pontos.
- A tabela original lista só as peças com japonês. Medido em 1920x1080 (cena 268): linha 1 em x 96 a 448 da tela de 640 = peças 4 a 25; folha inteira pintada não muda a janela.
- Peça = linha*16 + coluna, mais 512 na metade direita. A tela é o ponto do PNG mais 32; área do mapa: x 16 a 528.
- `images.py` (`JANELAS`, `alarga`) acrescenta à tabela as peças do desenho novo e recusa desenho fora delas; `desenha.py` (`encaixa`) põe cada linha dentro da sua janela.
- Visto no jogo sem corte: cenas 268 (CHR 544) e 266 (CHR 809).

## Vídeo ED4OP1
- Gravador (2026-12-23): `tools/desenha_filme.py saida.avi`; apaga o japonês quadro a quadro e escreve o inglês do TSV. Com a letra A/B/C, faz o logotipo do ED4OP2.
- Tocador na DLL: pronto (2026-12-23), em `runtime/ed4/src/movie.cpp`; ver a seção 2.6 de `docs/modernizacao_ed4.md`.
- No jogo vai só `LIB\ED4OP1.ovl` (`tools/legenda_filme.py`), desenhado por cima do original; o vídeo refeito serve de comparação.
- Visto no jogo com o mod: o arquivo regravado toca inteiro e o inglês aparece no lugar certo.
- Arquivo: MPEG-1 (programa), 544x320, 30 quadros/s (o cabeçalho diz 60), 170 s, cerca de 2,7 Mbps; som MP2 estéreo, 44,1 kHz, 192 kbps.
- Regravação: `-c:v mpeg1video -q:v 2 -qmin 1 -c:a copy`. Não é sem perda; a olho não foi comparado em movimento.
- Fundo preto (textos de 134, 141, 148 e 159 s): a caixa é pintada de preto. Nos outros 6, os traços claros e finos são preenchidos pela vizinhança.
- Não verificado: se o jogo original, sem o mod, toca o arquivo regravado; se há voz no som.

## Modernização (só descrição)
- Vídeo: DirectDraw com interfaces DirectDraw2 e Direct3D2 nas DLLs WIN565/555 (janela) e FULL565/555 (tela cheia). Filme por DirectShow (AMMultiMediaStream), pelas funções `CreateMovie`, `RenderMovie` e outras da DLL de desenho (tabela 0x1D24F50 a 0x1D24F64).
- Tela 640x480, 16 bpp. Área de mapa: 512x320, recorte 16,16,528,336 (0x4DC570). O resto é moldura (SYSTEM 0).
- Mapa: peças (MAP 0 a 73 e outras), tabela de blocos de 30.720 bytes e grade `MAP3` de 145.416 bytes com células de 10 bytes, provavelmente 128 por linha. Número de camadas: não descoberto.
- Ritmo: `Flip` (WIN565 0x10001020) espera com `Sleep` até o tempo do quadro; unidade de 1/15360 s, ou seja, base de 60 quadros/s. Opção FrameRate: x1, x2, x4, Fix.
- Mensagens do Windows em 0x4A2394 (PeekMessage e WaitMessage); o jogo corre fora desse laço.
- Entrada: DirectInput e joystick do WINMM (DXIDEV). Efeitos: DirectSound (DXSDEV).
- Música: `WAVEDV/*.WAV` com `.POS` de laço (DXWDEV) ou `MIDI/*.MID` (MIDIDEV).
- Opções em `HKCU\SOFTWARE\FALCOM\ED4_XP` (0x4A15CC).
- Saves: `%s%s\%s%.2d%d.sav` sob `Application Data\FALCOM\ED4_XP\SaveData`.
- Abertura: procura o disco `ED4_DVD` e `ED4_XP\LIB\PICTURE.DAT`. Nada foi mudado nisso.

## Fora da extração
- SYSTEM 33: 4 textos sem ponteiro (0x38C6 a 0x38FB, ルティスのナイフ e ブーメラン). SYSTEM 36: 2 nomes de ator.
- Nomes de ator no SCENARIO: só de desenvolvimento, usados nas notas. SYSTEM 44: lista em ASCII.
- ED4_ENV: "なし" do MFC, sem uso. Nome da fonte ＭＳ 明朝. Dados de versão dos arquivos.
- Instalador e SaveFolderUtility: ficam no disco, fora da pasta do jogo e comuns aos 3 jogos.
