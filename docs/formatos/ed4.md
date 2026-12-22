# ED4: 英雄伝説IV 朱紅い雫 (Windows, 2007), motor ED4_XP

**Estado (2026-12-22):** textos extraídos (28.847 linhas, 968 cenas) e reinserção pronta. Provas a, b e c passaram. Nada foi testado no jogo aberto.
**Próximo passo:** (1) abrir o jogo com `work/tmp/ed4/out/` e conferir falas longas e o comando novo 0x05; (2) decidir acentos e largura da letra; (3) redesenhar as imagens de `ed4_imagens.tsv` e o filme ED4OP1.

## Ferramentas
- `tools/ed4/extract.py`: grava as cenas e o manifesto (~20 s).
- `tools/ed4/insert.py TEXTOS.json SAIDA`: regrava os pacotes e os programas; recusa saída dentro de `work/game`.
- `tools/ed4/insert.py --check`: provas a e b (~22 s).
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
- b) Texto maior: 42.029 leituras iguais, 94.904 ponteiros na mesma instrução, 498 falas depois de 64 KB.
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
- Nunca usados: 05 06 07 08 10 1C 63 7F 80. Função dos comandos não citados: não descoberta.
- Cena acima de 64 KB: `insert.py` põe as falas mais longas no fim, lidas pelo comando 0x05 (código novo na seção `.ptbr` do exe). Não testado em execução.

## Letra
- Tudo por GDI: `CreateFontA` em 0x4265E0, ＭＳ 明朝 (0x4DA7B0), altura = tamanho, largura = metade, 8 a 32 pontos.
- Conjunto 0x80 (Shift-JIS) em 0x426612. Peso 700 a partir de 20 pontos. Desenho sem suavização, 1 bit por ponto (0x4267A0).
- Largura fixa: ASCII metade, japonês inteira.
- Avanço no diálogo: 0x480BB4, 0x480BD2, 0x480C0F. Na interface: 0x4808C5 a 0x480904.
- Teste do 1º byte de letra dupla: 0x480BC4 e 0x4808D1. Acento exige trocar o conjunto e esse teste; não feito.
- Fontes de 12, 14 e 16 pontos também vêm do SYSTEM (cargas em 0x4A2258 e 0x4A22CA); onde são usadas: não descoberto.

## Caixas e limites
- Quem quebra a linha é só o `{N}`. Não há quebra automática.
- Diálogo: 512x80 na posição 16,368; letra 16, linha de 20. São 4 linhas contando a do nome (3 com nome), ~62 letras ASCII.
- Livro: até 14 linhas, 46 bytes de largura. Menu: até 36 bytes por opção (medido no original).
- Descrição de item e magia: 2 linhas. Descrição de lugar: 3 linhas.
- Nome de lugar: 15 bytes fixos. Nome de lutador: 17 bytes fixos. Aumentar exige mexer no código; `insert.py` recusa maior.
- Entrada de nome pelo jogador: não encontrada. Os nomes são texto comum.

## Roteiros, modos e mundo comum
- Há um roteiro só. Nenhum segundo roteiro ou modo de história foi encontrado.
- "モードを選択してください" (0x4DA774) sai na tela de arquivo (0x425220), junto de "データがありません". Pela leitura, "modo" é a escolha Save, Load ou Erase; não confirmado na tela.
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

## Filmes
- `LOGO.avi`, `ED4OP1.avi`, `ED4OP2.avi`: MPEG-1 com som MP2 44,1 kHz, 60 quadros/s, apesar da extensão.
- LOGO 200x200, 5 s. OP1 544x320, 170 s: 10 textos queimados (no TSV). OP2 544x320, 123 s: só o logotipo.
- Fala ou canto nos filmes: não verificado (som não foi ouvido). OP1 e OP2 tocam em sequência (0x42A2E5).

## Modernização (só descrição)
- Vídeo: DirectDraw com interfaces DirectDraw2 e Direct3D2 nas DLLs WIN565/555 (janela) e FULL565/555 (tela cheia). Filme por DirectShow (CoCreateInstance).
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
