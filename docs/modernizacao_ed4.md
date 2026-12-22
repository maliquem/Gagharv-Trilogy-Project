# Modernização: ed4 (IV, A Tear of Vermilion)
Estado (2026-12-22): fase 1 feita. A DLL abre o jogo sem o DVD na unidade, escondido e mudo, e chega à primeira fala. O exe não muda no disco.
Próximo passo: fase 2, na ordem da seção 3. B1 a B4, B6 e janela visível: só com OK dela.

## 1. Como rodar
- Compilar: `sh runtime/build.sh ed4`, sempre pela fila. Sai `runtime/ed4/build/winmm.dll`.
- A DLL fica ao lado de `ED4_XP.EXE` na cópia de teste `work/dev/ed4`.
- Abrir, teclar e fotografar: `py -3 tools/play.py ed4 PASTA passos`. `GAG_OUT=2560x1440` simula a tela; `GAG_GAME_DIR` troca a cópia.
- Jogo já aberto: passo `vivo:ARQUIVO` e `tools/live.sh`.
- Autoteste sem jogo: `runtime/ed4/build/self_test.exe`.

## 2. Medido
- Título, narração, primeira fala, controle do personagem, casa, menu, gravação e carregamento: vistos em foto no original.
- Vila e saída do mapa: vistas na cópia com texto trocado. Batalha e loja: não abertas.
- 640x480, 16 bits (RGB565). O jogo confere os bits da área de trabalho em 0x4A20E8; a DLL responde.
- DirectDraw vem de import normal de `DLLDV\WIN565.DLL`. `CoCreateInstance` só serve aos vídeos (AMMultiMediaStream).
- Os vídeos são recusados pela DLL nesta fase: o jogo pula e segue.
- Trava de velocidade: `Flip` espera por timeGetTime; `FrameRate` do registro em 1/256 de 1/60 s.
- Mapa: anel de 33 x 21 blocos de 16 px (528x336), laço em 0x485360, um bloco em 0x485060.
- Cenário além da tela: 1 bloco de 16 px em cada direção, só para rolar. Em volta da janela há moldura pintada.
- Texto: `GetACP` do exe responde 932; sem isso o japonês sai embaralhado.
- Registro `SOFTWARE\FALCOM\ED4_XP`: respondido por `gagharv_options.ini` na pasta do jogo.
- Fontes prontas do jogo (SYSTEM 0x2D, 0x32, 0x2E): os sinais ! " ' ( ) ? ; [ ] e outros estão vazios; a 0x32 também não tem minúsculas.
- Disco: a DLL cria uma unidade de DVD virtual que aponta para `work/discs/ed4`. A conferência do jogo roda inteira e lê o arquivo verdadeiro.
- `fsetup.dll`: o jogo só pede `GetUserPath`; a DLL responde com a pasta `user` da cópia. Nada é instalado no Windows.
- Saves e registro: o registro da DLL (`gagharv_runtime.log`, linhas "Writes:") só mostra a pasta da cópia.
- A DLL confere os bytes dos endereços antes de mexer; se não baterem, não toca em nada.

## 3. Plano da fase 2
- 1º: separar mapa, sprites e interface (A12). Filtros, zoom e modo foto dependem disso.
- 2º: salvamento rápido (D3), porque D9 e os testes de percurso (F2) dependem dele.
- 3º: texto em HD (A7, D7, D8), junto com a fonte ocidental, que ela aprova por foto.
- 4º: mais cenário nas laterais (A4) e Smooth Motion (B5): os itens mais difíceis deste jogo.
- Tela larga: o anel de 33 x 21 blocos tem de crescer (limites em 0x485360) junto com a imagem do mapa. A moldura e o painel têm de ser reposicionados.
- Vídeos: tocar por outro caminho e desenhar no quadro da DLL.
- Por último: controle real, menu com a cara do jogo (D5), manual.

## 4. Régua (`C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`)
| item | estado | prova ou motivo | dificuldade |
|---|---|---|---|
| A1 | não provado | fotos do quadro final em 1920x1080, 2560x1440 e 3840x2160 (simuladas), imagem inteira e sem esticar; faltam 720p, 16:10, 21:9, 32:9 e 4:3 | baixa |
| A2 | não provado | código vem da base (`game_window.h`: DPI, sem borda, Alt+Enter, segundo monitor); não aberto em janela visível | baixa |
| A3 | não provado | menu do mod muda janela e tela cheia com o jogo aberto; não fotografado | baixa |
| A4 | não | medido: só 1 bloco de 16 px além da janela de 512x320; exige aumentar o anel de blocos e refazer a moldura | alta |
| A5 | não provado | preto liso de fábrica; o desfoque opcional vem da base | baixa |
| A6 | não provado | filtro só no cenário depende de separar camadas (A12) | alta |
| A7 | não | as letras são desenhadas pelo jogo em 640x480; letra em HD é da fase 2 | média |
| A8 | não provado | a imagem inteira cresce com a tela, então a interface não encolhe; conferir quando houver tela larga | baixa |
| A10 | não provado | passo de cor pronto na base; sem foto neste jogo | baixa |
| A11 | não provado | CRT Lottes pronto na base; sem foto neste jogo | baixa |
| A12 | não | mapa em anel próprio; ordem de desenho dos sprites em `WIN565.DLL` ainda não mapeada | alta |
| A13 | não | a base não tem saída HDR | média |
| A14 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A15 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A16 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A17 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A18 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A19 | não | molduras não feitas | baixa |
| A20 | não | zoom do mapa não feito | média |
| A21 | não | depende de amostra aprovada por ela | média |
| A22 | não provado | predefinições do CRT prontas na base; sem foto neste jogo | baixa |
| B1 | não provado, aguarda OK dela | - | média |
| B2 | não provado, aguarda OK dela | - | média |
| B3 | não provado, aguarda OK dela | - | baixa |
| B4 | não provado, aguarda OK dela | - | baixa |
| B5 | não | falta achar a lista de posições dos objetos | alta |
| B6 | não provado, aguarda OK dela | - | média |
| C1 | não provado | Xbox por XInput e controles da Sony por mensagens da janela, da base; não ligado neste jogo com controle real | baixa |
| C2 | não provado | os botões viram as teclas do jogo; falta percorrer tudo só no controle | média |
| C3 | não provado | da base; sem teste neste jogo | baixa |
| C4 | não provado | menu de remapear da base ligado às teclas deste jogo; sem teste | baixa |
| C5 | não | o jogo não mostra botões do controle | média |
| C6 | não provado | zona morta e velocidade do ponteiro no menu; o jogo não usa vibração | baixa |
| C7 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| D1 | não provado | menu em inglês aberto em foto com 4 páginas (General, Colors, Old TV, Controls); controle e mouse não testados | baixa |
| D2 | não provado | ajustes guardados pelo menu, visto em foto; falta abrir o jogo com arquivo estragado | baixa |
| D3 | não | precisa achar o estado do jogo na memória ou chamar a gravação do próprio jogo | alta |
| D4 | não | espera em `Flip` e `FrameRate` achados; falta acelerar só batalha e fala | média |
| D5 | não | falta o tema com as figuras do jogo (`menu_theme.h`) | média |
| D6 | não provado | Home reservada para o menu; falta conferir se o jogo usa F1 | baixa |
| D7 | não | precisa do gancho no texto das falas | média |
| D8 | não | velocidade do texto existe no jogo; tamanho da letra depende do texto em HD | alta |
| D9 | não | depende do D3 | alta |
| D10 | não | perfis não feitos | baixa |
| D11 | não provado | o jogo tem BGMVolume e SEVolume próprios; menu de som e silêncio fora da janela não conferidos | média |
| D12 | não provado | foto do quadro existe para teste; falta tirar a interface | média |
| E1 | não provado | a base recria o vídeo quando o dispositivo se perde; sem teste neste jogo | média |
| E2 | não provado | só há Windows 11 e uma placa neste PC | - |
| E3 | não provado | os testes rodam em pasta com espaços; acento é risco conhecido, por causa do `GetACP` 932 | média |
| E4 | não provado | gravou e carregou nas cópias; o save guarda a posição no roteiro (0x468744): save japonês trava a cópia com texto trocado | alta |
| E5 | não provado | o X da janela encerrou com código 0, com o menu do mod aberto ou fechado; Alt+F4 e saída pelo menu do jogo não testados | baixa |
| E6 | não provado | registro em `gagharv_runtime.log` e aviso de falha da base; falha não provocada | baixa |
| E7 | não provado | não testado pela Steam | baixa |
| F1 | não | título, fala, menu, gravar e carregar vistos por roteiro; faltam loja, batalha e vídeo (recusado) | alta |
| F2 | não | sem saves de meio e fim | média |
| F3 | não | vídeos recusados pela DLL; precisam de outro caminho | alta |
| G1 | não provado | instalador é de outra etapa (`tools/install.py`, de outro agente) | média |
| G2 | não provado | a DLL confere os bytes do exe antes de mexer; exe diferente não testado | baixa |
| G3 | não | manual não escrito | baixa |
