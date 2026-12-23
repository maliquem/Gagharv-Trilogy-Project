# Modernização: ed5 (V, Cagesong of the Ocean)
Estado (2026-12-22): fase 1 feita; da fase 2, camadas e filtros por camada (A6, A12) feitos. A DLL abre o jogo sem o DVD na unidade, escondido e mudo, e chega à primeira fala. O exe não muda no disco.
Próximo passo: salvamento rápido (D3), depois a ordem da seção 3. B1 a B4, B6 e janela visível: só com OK dela.

## 1. Como rodar
- Compilar: `sh runtime/build.sh ed5`, sempre pela fila. Sai `runtime/ed5/build/ddraw.dll`.
- A DLL fica ao lado de `Ed5_xp.exe` na cópia de teste `work/dev/ed5`.
- Abrir, teclar e fotografar: `py -3 tools/play.py ed5 PASTA passos`. `GAG_OUT=2560x1440` simula a tela; `GAG_GAME_DIR` troca a cópia.
- Jogo já aberto: passo `vivo:ARQUIVO` e `tools/live.sh`.
- Autoteste sem jogo: `runtime/ed5/build/self_test.exe`.
- Camadas: `GAG_LAYERS=1` no `play.py`; cada `quadro:nome` deixa também `nome.layers.png` (verde = cenário, vermelho = sprite ou desconhecido, azul = interface), `.scenery.png` (mapa sem personagens), `.raw.png` (quadro do jogo) e `.plain.png` (mesma imagem sem os filtros).

## 2. Medido
- Título, abertura, primeira fala, controle do personagem, menu, gravação e carregamento: vistos em foto no original.
- Entrar em casa e falar com morador: vistos na cópia de prova com texto trocado. Loja e batalha (começo, turnos e derrota): vistas em cópia de prova com o roteiro trocado. Vídeo: não aberto.
- 640x480, 8 bits com paleta, 60 Hz.
- Trava de velocidade: múltiplos de 16 ms por quadro (0x498F80).
- Mapa: janela de 576x352 em (32,16), 72 x 44 blocos de 8 px. Mapa de origem com 320 blocos de largura.
- Cenário além da tela: nenhum. A janela é preenchida exata; em volta há moldura pintada.
- As falas são desenhadas por cima do mapa.
- Disco: a DLL cria uma unidade de DVD virtual que aponta para `work/discs/ed5`. A conferência do jogo roda inteira e lê o arquivo verdadeiro.
- `fsetup.dll`: o jogo só pede `GetUserPath`; a DLL responde com a pasta `user` da cópia. Nada é instalado no Windows.
- Saves e registro: o registro da DLL (`gagharv_runtime.log`, linhas "Writes:") só mostra a pasta da cópia.
- A DLL confere os bytes dos endereços antes de mexer; se não baterem, não toca em nada.

## 2.1 Camadas (`runtime/ed5/src/layers.cpp`)
- Imagens do jogo: [0x4D694C] = tela, [0x4D6950] = próxima tela. Trava 0x49B840: [0x6BB76C] = pontos, [0x6BB708] = passo da linha.
- Quem desenha o mapa: ponteiro [0x4D5298], posto em 0x428B59 (campo, 0x423380) e em 0x40FF5A (batalha, 0x423FD0). A DLL troca os dois valores.
- Com filtro ligado, a DLL manda desenhar o mapa duas vezes: primeiro sem personagens, para guardar o cenário, depois normal.
- Na vez sem personagens não rodam: 0x420180 (0x4235E1) e 0x4202E0 (0x4243B1), que põem personagens; 0x442510 (efeitos), 0x40CC20 (números) e 0x40CC80 (marca), só da batalha; e o efeito [0x4D52C0].
- Contadores guardados e devolvidos entre as duas vezes: [0x4D6924], tremores [0x6A6C2C] e [0x6A6C6C].
- [0x6A6FA0] com 0x2000 ou 0x400: o mapa não é redesenhado, e a DLL não repete.
- Casas do mapa: 37x23 de 16 pontos, em anel. Camada 0 em [0x4D6374], camada 1 em [0x4D6378]. De 0xC00 em diante, a casa é feita de peças.
- Peças de 28 bytes em [0x4D52B0], começo da lista em 0x4D4A68. Peça de 0xE00 em diante = personagem, monstro ou objeto móvel.
- Cor não separa sprite de mapa: os dois usam 16 a 87. Por isso a marca do personagem sai das peças.
- Janelas: 0x451060, 32 chamadas. A DLL guarda os cantos de cada uma e só a conta enquanto os cantos continuam na tela.
- Nome e vida dos inimigos: 0x451AB0, chamado pela tabela da classe em 0x4ACABC.
- Moldura: os pontos em volta do mapa, comparados com os do último desenho (90% ou mais iguais).
- Cenário = ponto da tela igual ao mapa sem personagens e fora da marca de personagem. O filtro do cenário lê só esse mapa.
- Interface = moldura, painel de baixo, janelas, nomes, números e marca de vez da batalha. Personagem visto através de janela continua sprite.
- Desconhecido = sprite, sem filtro: efeitos, transições, fundo do título, logotipo e capítulo no menu, ponteiro sobre o mapa, telas inteiras sem mapa.
- Ponteiro sobre a moldura ou sobre janela, ícones de item e ícones de ação no painel: contam como interface.
- Imagem de fábrica: igual ponto a ponto à da DLL anterior no menu do título, em 1920x1080; na caverna e no menu sobre ela, só diferem pontos que já se mexem sozinhos na DLL anterior (água e luz).
- Com os dois filtros em "Same as picture" (de fábrica) ou com o CRT ligado, o mapa é desenhado uma vez só e nada é anotado.
- Custo dos filtros em tempo de quadro: não medido. O mapa desenhado duas vezes entra nessa conta.
- Batalha chamada fora do lugar certo, ou sem o roteiro de entrada do mapa, trava em 0x4086BC (caminho do inimigo). Visto só com o atalho de teste, e igual na DLL anterior.

## 3. Plano da fase 2
- 1º: separar mapa, sprites e interface (A12): feito em 2026-12-22.
- 2º: salvamento rápido (D3), porque D9 e os testes de percurso (F2) dependem dele.
- 3º: texto em HD (A7, D7, D8), junto com a fonte ocidental, que ela aprova por foto.
- 4º: mais cenário nas laterais (A4) e Smooth Motion (B5): os itens mais difíceis deste jogo.
- Tela larga: a janela de 576 px pode crescer, porque o mapa de origem tem 320 blocos (2560 px); falta provar que o motor aceita outro tamanho.
- A moldura e o painel de baixo têm de ser reposicionados.
- Por último: controle real, menu com a cara do jogo (D5), manual.

## 4. Régua (`C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`)
| item | estado | prova ou motivo | dificuldade |
|---|---|---|---|
| A1 | não provado | fotos do quadro final em 1920x1080, 2560x1440 e 3840x2160 (simuladas), imagem inteira e sem esticar; faltam 720p, 16:10, 21:9, 32:9 e 4:3 | baixa |
| A2 | não provado | código vem da base (`game_window.h`: DPI, sem borda, Alt+Enter, segundo monitor); não aberto em janela visível | baixa |
| A3 | não provado | menu do mod muda janela e tela cheia com o jogo aberto; não fotografado | baixa |
| A4 | não | medido: nada além da janela de 576x352; o mapa de origem tem 2560 px, então há cenário para mostrar, mas a janela e a moldura precisam mudar | alta |
| A5 | não provado | preto liso de fábrica; o desfoque opcional vem da base | baixa |
| A6 | sim | fotos com e sem filtro em 1920x1080, 2560x1440 e 3840x2160 (simuladas), em vila, loja e batalha: só cenário e interface mudam, 0 pontos de sprite alterados; desligado de fábrica | alta |
| A7 | não | as letras são desenhadas pelo jogo em 640x480; letra em HD é da fase 2 | média |
| A8 | não provado | a imagem inteira cresce com a tela, então a interface não encolhe; conferir quando houver tela larga | baixa |
| A10 | não provado | passo de cor pronto na base; sem foto neste jogo | baixa |
| A11 | não provado | CRT Lottes pronto na base; sem foto neste jogo | baixa |
| A12 | sim | camadas vistas em foto: vila, casa, estrada, caverna, navio, fala, menus, equipamento, itens, gravar, loja e batalha; seção 2.1; não vistos: magias, mapa de rota, mapas de meio e fim de jogo | alta |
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
| D4 | não | trava em 0x498F80 (n x 16 ms) achada; falta acelerar só batalha e fala | média |
| D5 | não | falta o tema com as figuras do jogo (`menu_theme.h`) | média |
| D6 | não provado | Home reservada para o menu; falta conferir se o jogo usa F1 | baixa |
| D7 | não | precisa do gancho no texto das falas | média |
| D8 | não | velocidade do texto existe no jogo; tamanho da letra depende do texto em HD | alta |
| D9 | não | depende do D3 | alta |
| D10 | não | perfis não feitos | baixa |
| D11 | não provado | o jogo já tem BGM e volume no menu Outros; volumes separados e silêncio fora da janela não conferidos | média |
| D12 | não provado | foto do quadro existe para teste; falta tirar a interface | média |
| E1 | não provado | a base recria o vídeo quando o dispositivo se perde; sem teste neste jogo | média |
| E2 | não provado | só há Windows 11 e uma placa neste PC | - |
| E3 | não provado | os testes rodam em pasta com espaços; faltam acento, só leitura e outros idiomas do Windows | média |
| E4 | não provado | gravou e carregou nas cópias; saves e teclas reais dela não usados; saída no meio da gravação não testada | média |
| E5 | não provado | o X da janela encerrou com código 0, com o menu do mod aberto ou fechado; Alt+F4 e saída pelo menu do jogo não testados | baixa |
| E6 | não provado | registro em `gagharv_runtime.log` e aviso de falha da base; falha não provocada | baixa |
| E7 | não provado | não testado pela Steam | baixa |
| F1 | não | título, fala, menu, gravar e carregar vistos por roteiro; loja e batalha só em cópia de prova; falta vídeo | média |
| F2 | não | sem saves de meio e fim | média |
| F3 | não | vídeos e finais não abertos; legendas são da tradução | alta |
| G1 | não provado | instalador é de outra etapa (`tools/install.py`, de outro agente) | média |
| G2 | não provado | a DLL confere os bytes do exe antes de mexer; exe diferente não testado | baixa |
| G3 | não | manual não escrito | baixa |
