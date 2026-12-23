# Modernização: ed4 (IV, A Tear of Vermilion)
Estado (2026-12-23): fase 1 feita; da fase 2, feitos: camadas e filtros por camada (A6, A12), texto em HD com rótulos e títulos (A7), histórico de falas (D7), salvamento rápido (D3) e automático (D9), acelerar 2x/3x (D4), foto (D12), tema do menu (D5), vídeos (F3) e o percurso em inglês por roteiro (seção 2.11). A DLL abre o jogo sem o DVD na unidade, escondido e mudo. O exe não muda no disco.
Próximo passo: ela escolher a fonte pelas fotos de `docs/fotos_fonte/ed4/` e aprovar o tema; depois o 4º item da seção 3 e o controle real. B1 a B4, B6 e janela visível: só com OK dela.

## 1. Como rodar
- Compilar: `sh runtime/build.sh ed4`, sempre pela fila. Sai `runtime/ed4/build/winmm.dll`.
- A DLL fica ao lado de `ED4_XP.EXE` na cópia de teste `work/dev/ed4`.
- Abrir, teclar e fotografar: `py -3 tools/play.py ed4 PASTA passos`. `GAG_OUT=2560x1440` simula a tela; `GAG_GAME_DIR` troca a cópia.
- Jogo já aberto: passo `vivo:ARQUIVO` e `tools/live.sh`.
- Autoteste sem jogo: `runtime/ed4/build/self_test.exe`.

## 2. Medido
- Título, narração, primeira fala, controle do personagem, casa, menu, gravação e carregamento: vistos em foto no original.
- Vila e saída do mapa: vistas na cópia com texto trocado. Loja, campo (Sheep Road) e batalha: vistos na cópia em inglês.
- 640x480, 16 bits (RGB565). O jogo confere os bits da área de trabalho em 0x4A20E8; a DLL responde.
- DirectDraw vem de import normal de `DLLDV\WIN565.DLL`. `CoCreateInstance` só serve aos vídeos (AMMultiMediaStream), que a DLL substitui (seção 2.6).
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

## 2.1 Camadas (`runtime/ed4/src/layers.cpp`)
- Imagens do jogo: tela [0x1D24F8C], quadro [0x1D24F90], janelas [0x1D24F98]. A imagem do DirectDraw fica em +8 do objeto.
- Tabela de funções de desenho: 0x1D24E18 em diante, preenchida por 0x491670 (chamada em 0x4A259A). A DLL troca as 16 `DrawChip*` (0x1D24E88 a 0x1D24EC4) logo depois.
- Área do mapa: retângulo em 0x4DC570 (16,16 a 528,336). Duas cenas da história usam outro lugar: lá a imagem fica de fábrica.
- Mapa sem personagens: 0x485EE0, chamado em 0x486355. A DLL copia a área nesse instante; água animada e área escurecida da batalha já estão nela.
- Personagem, monstro, objeto e rosto: `DrawChip*` chamada de 0x41C9A0 a 0x41DB60. A DLL refaz a máscara da peça e anota os pontos. Ponto coberto por árvore ou parede (cobertura 32) continua cenário.
- Janela, ícone e borda usam outro código (0x41E230) e por isso não são anotados.
- Fim do desenho do mapa: 0x40CF90, chamado em 0x42E1FA. O que mudou no quadro e não foi anotado (efeito, balão, número de dano, barra de vida, ícones de ação) conta como sprite, com 1 ponto de folga em volta.
- Janelas: [0x4E26A0], lugares de 0x414 bytes a partir de +0x34, primeira em +0x10, deslocamento em +0x24. Borda de 16 pontos só na classe que usa 0x48F100.
- Menu: byte +2 de [0x4E26A0]. O fundo é uma cópia escura do quadro; conta como interface, menos onde havia personagem.
- Moldura: imagem desenhada por 0x45F9C0 (chamada em 0x42FD0F), comparada em volta da área do mapa (90% ou mais iguais). Sem moldura (título, abertura): imagem de fábrica.
- Personagem visto através de janela translúcida continua sprite. Letra ou ícone em cima dele também fica sem filtro nesses pontos.
- Desconhecido = sprite, sem filtro: transições, mapa-múndi (0x490C20) e ponteiro sobre o mapa.
- Se algum byte conferido não bater, a DLL não toca em nada (`layers_match`).
- Com os filtros desligados, a conta dos donos não roda; ficam a cópia da área do mapa (duas por quadro) e a anotação das peças. Custo em tempo de quadro: não medido.
- Imagem de fábrica: com os filtros desligados, 0 pontos diferentes da DLL anterior fora do que o próprio jogo animou entre as duas fotos; loja, fala, menus e rua em 1920x1080 e 2560x1440; em 3840x2160 a comparação da mesma cena vale só para a rua e o menu dela (a loja saiu fora de passo entre as duas DLLs). Batalha não comparada com a DLL anterior.
- Queda sem causa provada: 0xC0000005, 2 vezes em 2026-12-22, uma delas ao abrir a loja com foto pedida no mesmo instante. Não voltou: ver a seção 2.5.
- Ferramenta de foto: desde o commit 0be555e a foto sai na linha do desenho, e a com filtro sai com filtro (seção 2.5).

## 2.2 Texto em HD (`runtime/ed4/src/text.cpp`, `runtime/common/hd_text.*`)
- Funcionamento igual ao do III: o jogo desenha a sua letra, a DLL tira da imagem final as que ainda estão lá e desenha as mesmas em alta resolução.
- Toda letra passa por uma função: 0x480840 (fonte 0x1D22F38, tamanho em +0x38: 12, 14, 16 ou 24). Só duas chamadas: 0x4808F9 (texto simples) e 0x480C05 (texto com comandos).
- Texto simples: 0x4808A0 (22 chamadas). Centralizado: 0x480920. Texto com comandos: 0x480A30, uma letra por chamada; 0x480C70 chama até o fim.
- Fala letra a letra: 0x479F24. Fala refeita depois de uma janela: 0x47A073. Nome de quem fala: 0x479E1B e 0x47A030.
- O jogo pula o espaço sem desenhar; a DLL avisa `hd_text` por conta própria.
- Lista ou painel escrito no meio de uma fala não tira a fala do lugar: texto escrito de uma vez usa caneta própria (`begin(..., whole)`). O III ainda não passa esse aviso.
- Onde o jogo escreve: quadro, imagem das janelas [0x1D24F98] e cópia escura do menu ([0x4E26A0]+0x20). As duas últimas começam no canto de [0x4E26A0]+0x24.
- Cor: degradê de cima para baixo, da figura 64 + cor de SYSTEM 7. Sombra preta 1 ponto abaixo e à direita, só onde ela aparece no original (janela translúcida não mostra).
- `hd_text` ganhou: letras de até 24 pontos em proporção, degradê com sombra e letra cujo desenho passa do avanço. O III não usa nada disso.
- Continuam na letra original: SAVE/LOAD/EXIT gravados na moldura, "UP!!"/"DOWN", "BP", logotipo, nomes do mapa-múndi (são arte) e letras japonesas.
- Nome de lugar na lista de saves: o maior possível (15 letras) e a data cabem inteiros, com espaço entre os dois.
- `hd_text=0`: quadro do jogo igual ponto a ponto à DLL anterior fora do que o jogo anima (pessoas, água, contorno que pisca, título aceso); casa, rua, loja, fala, menus, saves, campo e batalha em 1920x1080.
- Loja e comparação de equipamento: a DLL põe o contorno da quantidade no número e afasta os números de "Magic", "Resist" e "Speed" (commit 7c40327). Vale também com `hd_text=0`.
- Troca de tela e abertura do menu (mistura de 0,2 s): a letra já aparece em HD e acompanha a mistura (commit cc8b06a). Visto em foto a cada passo. Escurecimento da tela inteira: não fotografado.
- Não vistos: ver o fim da seção 2.11.
- Custo por quadro: não medido.

### Rótulos, números e títulos (`runtime/ed4/src/labels.cpp`)
- Em HD: "Lv.", HP, MP, AT e seus números, "ROZE", "PISCA" e os títulos dos menus, com o degradê e a sombra das letras do jogo.
- "ROSE" virou "ROZE", a grafia da tradução. Com `hd_text=0` o disco do painel ainda diz ROSE (é imagem); o preço da loja diz ROZE.
- "----" sai com traços separados em Palatino Linotype.
- Título aceso do menu: branco, como no original; a luz ao lado da palavra acompanha.
- Visto em 1920x1080: painel, menu, Save/Load, loja, título do jogo e trocas de tela.

## 2.3 Histórico de falas
- Página "Dialogue" do menu do mod, da base. Nome e texto entram quando a fala começa (0x479D80) e a cada letra (0x479F24).
- Fora do histórico: descrição de lugar do mapa-múndi (chamada 0x490F20), avisos e livros (janela 0x459A30).

## 2.4 Salvamento rápido (`runtime/ed4/src/quick.cpp`)
- F5 grava, F9 carrega; trocam-se na página "Controls". O jogo usa F1, F2, F3 e F10 (tabela de teclas em 0x1D228C0).
- Arquivo: `SaveData\QUICK.DAT`, ao lado dos saves; o jogo nunca abre esse nome. Conteúdo: 12 bytes (marca, tamanho, soma) e o save que o próprio jogo escreve.
- Gravar: o jogo grava em `QSV.TMP` (0x4930A0, pelo comando 0x469E20 do roteiro, que segura o erro); a DLL confere, junta a soma e troca o arquivo de uma vez.
- Carregar: soma conferida, e a mesma sequência do "Load" do menu (0x430E07).
- Momento seguro: a pergunta de 0x46DC8E, a mesma que aceita F1. O jogo só chega ali com o personagem solto no campo. A gravação acontece em 0x4A08E2, na linha do jogo.
- Fora dali: "You cannot save right now" ou "You cannot load right now", e nada muda.
- Visto: gravar, andar, carregar, gravar de novo; recusa em fala, loja, menu, batalha e título; sem arquivo; 1 byte trocado; arquivo travado; pasta que não deixa gravar. O arquivo anterior ficou intacto nas falhas.
- Não visto: recusa no meio de uma cena da história e no mapa-múndi.

## 2.5 Linhas de execução e o teste da queda
- A janela e o desenho do jogo são linhas de execução separadas (0x4A2351 cria a do jogo). A DLL só chama funções do jogo pela linha dele.
- Teste de 2026-12-23, filtros FSR 1 no cenário e na interface e texto em HD: a loja aberta e fechada 40 vezes por rodada, com foto na abertura, ao fechar e na abertura seguinte (120 fotos).
- Resultado: 2 rodadas, 80 aberturas e 240 fotos, nenhuma queda e nenhuma foto com filtro saindo sem filtro. A causa das 2 quedas continua sem prova; a troca da foto para a linha do desenho é a explicação provável.

## 2.6 Vídeos (`runtime/ed4/src/movie.cpp`)
- São três, em `LIB`: `LOGO.avi` ao abrir; `ED4OP1.avi` e `ED4OP2.avi` em "New Game", um depois do outro.
- Vídeo em inglês: `LIB\ED4OP1.avi` na pasta do jogo, mesmo nome e lugar do original. A DLL procura primeiro ali e depois em `ED4_XP\LIB\` do disco.
- O jogo chama seis funções da DLL de desenho pela tabela 0x1D24F50 a 0x1D24F64 (criar, soltar, desenhar, tocar, parar, volume). A DLL põe as dela no lugar; o laço do jogo (0x45CBD0) continua o mesmo.
- Decodificação: DirectShow do Windows (SampleGrabber e Null Renderer). Nada foi instalado nem baixado.
- Ritmo: "desenhar" espera a próxima imagem na hora dela, pelo relógio do som; espera no máximo 50 ms, então o jogo nunca fica preso ali.
- Imagem: entra no lugar do quadro do jogo, na altura da tela e na proporção dela, com preto em volta. O original a punha em 544x320 no meio de 640x480.
- Vídeo com menos de 240 linhas (LOGO) fica pequeno no meio, como no original.
- LOGO sai com 208 colunas em vez de 200: é a largura do decodificador, e as 8 a mais são pretas.
- Pular: as mesmas teclas do jogo ([0x1D22874], bit 2): Enter, Espaço, Esc, Shift, 0 e Enter do teclado numérico, e os botões do mouse. Cada toque pula um vídeo.
- Ao pular, o jogo escurece em 32 passos (0x45CD50); a DLL escurece a imagem e abaixa o som juntos.
- Volume: o da música do jogo (0x1D22C34), em decibéis como no original.
- Vídeo ausente ou estragado: linha "Video ...: not shown" no registro, e o jogo segue sem ele.
- Registro ao fechar cada vídeo: imagens mostradas e perdidas, segundos de vídeo e de relógio, atraso da imagem em relação ao som.
- Medido em 1920x1080, vídeos inteiros: LOGO 5,27 s em 5,31 s; OP1 170,00 s em 170,04 s; OP2 123,27 s em 123,30 s. Atraso médio de 1,0 a 2,3 ms, máximo de 33,3 ms. São 30 imagens por segundo.
- Esse atraso não inclui o da placa de som nem o do desenho na tela.
- Visto em foto: 1920x1080, 2560x1440, 3840x2160 e 1024x768 (simuladas); inglês nos textos do OP1; menu do mod aberto, perda de foco e F11 no meio; X da janela no meio (saiu com código 0).
- Pular visto com Enter, Espaço, Esc, clique e controle simulado (A no LOGO e no OP1, B no OP2).
- Imagens perdidas: 0 a 5 por vídeo fora do escurecimento, estimado de uma rodada sem fotos no meio; cerca de 17 no escurecimento, em que o jogo só dá 32 passos. Atraso máximo nessa rodada: 60,4 ms.
- Não visto: som ouvido por alguém, janela visível, controle real, filtros e TV antiga por cima do vídeo, volume mudado no jogo.
- Acelerar não muda o vídeo: Tab segurado por 20 s e 30 s no OP1, 170,00 s de vídeo em 170,03 s. Durante um vídeo `may_hurry` responde não.
- F12 fotografa o quadro do vídeo. F8 recusa com "No photo without the interface right now": ali não há mapa. O menu abre por cima e o vídeo segue.
- III e V: os vídeos do V (`.mmv`) são desenhados pelo próprio jogo e aparecem com o mod (visto o começo da abertura); o III não tem arquivo de vídeo. Nada a consertar neles.

## 2.7 Acelerar (D4, `may_hurry` em `runtime/ed4/src/quick.cpp`)
- Tab ou RB: segura ou liga/desliga, 2x ou 3x (`[game] fast_speed`, `fast_key`; página "Game"). De fábrica: segurar, 2x.
- O relógio que o jogo lê (`timeGetTime`) anda mais depressa e nunca volta. Nenhum quadro de lógica é pulado.
- Vale: batalha, fala e cena. Não vale: andar, menu, título, listas e escolhas ([0x4E26A0]+0x18 maior que 0).
- Volta a valer 600 ms depois da última vez que a pessoa pôde andar; um passo dura bem menos.
- Medido pelo relógio do jogo, 3x ligado: fala 3,0x; batalha 3,0x; andar, título, saves, menu e lista de magias da batalha 1,0x.
- Música: DXWDEV e MIDIDEV não importam `timeGetTime`. Não ouvida.

## 2.8 Salvamento automático (D9)
- Ao trocar de mapa (0x42D9F8), assim que a pessoa pode andar. O save é o que o próprio jogo escreve, como no F5.
- Arquivos: `SaveData\GAGAUTO1.DAT` a `GAGAUTO5.DAT`, em rodízio, da base. O jogo abre saves pelo número e não lista a pasta (lido no executável).
- O save do jogo tem tamanho variável (8 a 20 KB); a DLL completa com zeros até 128 KB, porque a base pede tamanho fixo.
- O jogo já tem o seu: em algumas trocas de mapa grava no lugar 0. A DLL não mexe nele.

## 2.9 Foto (D12)
- F12: a imagem como está na tela. F8: só o mapa e os personagens (1152x720 em tela de 1080 linhas), sem janelas, painel e ponteiro.
- Pasta: `Imagens\The Legend of Heroes IV`. Nos testes: `photos` ao lado do jogo.
- Título: F8 só tira o ponteiro. Vídeo: F8 recusa, porque ali não há mapa.

## 2.10 Tema do menu (D5, `runtime/ed4/src/theme.cpp`)
- Moldura: as 8 peças de 16x16 das janelas do jogo. Ponteiro: o nº 8 da tabela [0x1D22868]+0x1F0. Cores: tiradas do menu do jogo.
- Tudo é lido da memória do jogo ao abrir o menu; nada do jogo está no repositório.
- Fonte Palatino Linotype. Imagem ainda não lida: fica o tema simples.

## 2.11 Percurso em inglês (F1, F2)
- Feito por roteiro, em cópias de `work/tmp/runtime/ed4_texto`: o jogo é levado ao mapa pedido, a conversa é aberta e cada passo vira foto. Não é uma partida jogada do começo ao fim.
- Mapas: cerca de 60, do prólogo ao fim (números 2 a 380). Nenhuma letra cortada, fora da caixa ou original onde devia ser HD.
- Lojas: mapas 2, 40, 46 e 125. Hospedagens: 7 e 55. Guilda: 3. Livro: "Saphy the Swordswoman, Volume 1", na biblioteca do mapa 5, só o começo. Mapa-múndi: aberto pelo item, visto inteiro.
- Batalhas: Sheep Road até a vitória e "Level Up!"; caverna do mapa 203 com 6 técnicas; chefe Belias (368); mapa 336. Derrota: "You lost the battle" e volta ao último save.
- Título de parte e narração: mapas 50, 266, 268 e 270. Encerramento: mapa 61, créditos e cronologia até o fim, epílogo no navio (307, entrada 2, com o sinal que o comando 87 liga).
- Letra em HD solta depois que a fala fecha (defeito visto no ed5): busca automática em cerca de 640 pares de foto e quadro do jogo, com os maiores casos conferidos a olho; nenhuma.
- Japonês que sobrou, todo em imagem e já em `traducao/ed4/imagens.tsv`: comandos do anel de batalha (LIB/BATTLE.DAT 778), títulos de parte (LIB/CHR.DAT 809 e 544, CHR.DAT 808), créditos e cronologia (EFFECT.DAT 44).
- Loja: o lugar do aviso "Not enough roze." fica mais escuro depois que ele fecha. É do jogo: igual com a DLL antiga e `hd_text=0`.
- Queda causada pelo teste, não pelo mod: a barra de vida tem largura vida x 47 / máximo, sem limite (0x479770). Vida posta à mão acima do máximo derruba o jogo quando o nível sobe e o máximo é recalculado (0x45ED50). Com vida normal, a mesma luta termina bem.
- Queda causada pelo teste: batalha chamada por fora do roteiro repete o comando 20 dentro da própria batalha até acabar a memória. Zerar a linha do roteiro ao carregar resolve.
- Não vistos: páginas seguintes dos livros, descrição de lugar no mapa-múndi, chefe final, batalha em todas as regiões e a história jogada em ordem. Em 247, 45 e 113 o grupo não coube ("Cannot form up. Retreating."); em 274, 214 e 93 a luta travou nas posições forçadas.

## 3. Plano da fase 2
- 1º: separar mapa, sprites e interface (A12): feito em 2026-12-22.
- 2º: salvamento rápido (D3) e automático (D9): feitos em 2026-12-23.
- 3º: texto em HD e histórico (A7, D7, D8): feitos em 2026-12-23; falta a escolha da fonte por ela.
- 4º: mais cenário nas laterais (A4) e Smooth Motion (B5): os itens mais difíceis deste jogo.
- Tela larga: o anel de 33 x 21 blocos tem de crescer (limites em 0x485360) junto com a imagem do mapa. A moldura e o painel têm de ser reposicionados.
- Vídeos (F3): feito em 2026-12-23.
- Acelerar (D4), foto (D12) e tema do menu (D5): feitos em 2026-12-23; falta a aprovação do tema por ela.
- Por último: controle real e manual.

## 4. Régua (`C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`)
| item | estado | prova ou motivo | dificuldade |
|---|---|---|---|
| A1 | sim | imagem inteira e sem esticar em 1280x720, 1920x1080, 1920x1200, 2560x1080, 2560x1440, 3840x1080, 3840x2160 e 1024x768 (simuladas), com e sem menu | baixa |
| A2 | não provado | código vem da base (`game_window.h`: DPI, sem borda, Alt+Enter, segundo monitor); não aberto em janela visível | baixa |
| A3 | não provado | menu do mod muda janela e tela cheia com o jogo aberto; não fotografado | baixa |
| A4 | não | medido: só 1 bloco de 16 px além da janela de 512x320; exige aumentar o anel de blocos e refazer a moldura | alta |
| A5 | sim | preto de fábrica e desfoque como opção, em foto | baixa |
| A6 | sim | fotos com e sem filtro em 1920x1080, 2560x1440 e 3840x2160 (simuladas): só cenário e interface mudam, 0 pontos de sprite alterados; desligado de fábrica | alta |
| A7 | não provado, falta a escolha da fonte por ela | letra na resolução da tela em fala, loja, menus, equipamento, itens, saves, batalha, painel, rótulos, títulos de menu, narração do início, epílogo e subida de nível, em 1920x1080; loja e menus também em 1280x720 e 3840x2160 (simuladas); três fontes em `docs/fotos_fonte/ed4/`; limites na seção 2.2 | média |
| A8 | não provado | a imagem inteira cresce com a tela, então a interface não encolhe; conferir quando houver tela larga | baixa |
| A10 | sim | neutra: 0 pontos diferentes em 1920x1080 (em 3840x2160 só a gente animada); brilho e gama mudam a imagem, em foto | baixa |
| A11 | sim | CRT Lottes com o mesmo aspecto em 1920x1080, 2560x1440 e 3840x2160 (simuladas), em foto | baixa |
| A12 | sim | loja, fala, menu, formação, equipamento, itens, magias, rua, campo, batalha e início da história com 0 pontos de sprite alterados; cada filtro visto em pelo menos um tamanho; não vistos: mapa-múndi (pede um item), efeito de magia e as duas cenas com a área deslocada | alta |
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
| D2 | sim | ajustes guardados pelo menu; arquivo com lixo e arquivo cortado no meio abrem com os valores de fábrica no que falta | baixa |
| D3 | sim | F5 e F9, arquivo separado, só no campo; falha e arquivo estragado vistos (seção 2.4); o automático ao trocar de área é o D9 | alta |
| D4 | sim | seção 2.7; velocidade medida pelo relógio do jogo; música não ouvida | média |
| D5 | sim | seção 2.10; as 8 páginas em foto em 1920x1080, 640x480, 3840x2160 e 2560x1080 (simuladas); aprovação dela pendente | média |
| D6 | não provado | Home (menu), F5, F9, F8, F12 e Tab; o jogo usa F1, F2, F3 e F10 (tabela 0x1D228C0) e a DLL não toca nelas; troca de teclas sem teste | baixa |
| D7 | não provado | página "Dialogue" no menu do mod (seção 2.3); roda do mouse, controle real e conversa longa sem teste | média |
| D8 | não provado | tamanho de 80% a 110% no menu, visto nos dois extremos em loja e menus, sem refazer linhas nem páginas; a velocidade do texto já existe no jogo | alta |
| D9 | sim | seção 2.8; lista, carga e rodízio dos 5 arquivos vistos | alta |
| D10 | não | perfis não feitos | baixa |
| D11 | não provado | o jogo tem BGMVolume e SEVolume próprios; menu de som e silêncio fora da janela não conferidos | média |
| D12 | sim | seção 2.9 | média |
| E1 | não provado | a base recria o vídeo quando o dispositivo se perde; sem teste neste jogo | média |
| E2 | não provado | só há Windows 11 e uma placa neste PC | - |
| E3 | não provado | os testes rodam em pasta com espaços; acento é risco conhecido, por causa do `GetACP` 932 | média |
| E4 | sim | gravar troca o arquivo inteiro de uma vez; no jogo, 3 mortes com F5 repetido (23, 18 e 18 gravações), QUICK.DAT inteiro nas três e nenhum resto; saves reais dela não usados; o save guarda a posição no roteiro (0x468744): save japonês trava a cópia com texto trocado | alta |
| E5 | sim | código 0 no X da janela (menu do mod aberto ou fechado) e no "Exit" do título; Alt+F4 não testado | baixa |
| E6 | não provado | registro em `gagharv_runtime.log` e aviso de falha da base; falha não provocada | baixa |
| E7 | não provado | não testado pela Steam | baixa |
| F1 | não | percurso em inglês por roteiro (seção 2.11): cerca de 60 mapas, lojas, hospedagens, guilda, livro, mapa-múndi, batalhas com técnica, vitória, subida de nível, derrota, encerramento e créditos, sem defeito do mod; os três vídeos inteiros; falta jogar a história em ordem | alta |
| F2 | não | mapas do meio e do fim abertos por roteiro a partir de um save do começo; sem saves verdadeiros de meio e fim | média |
| F3 | não provado | os três vídeos tocam inteiros, no tempo certo, e podem ser pulados (seção 2.6); falta ouvir o som, janela visível e controle real | alta |
| G1 | não provado | instalador é de outra etapa (`tools/install.py`, de outro agente) | média |
| G2 | não provado | a DLL confere os bytes do exe antes de mexer; exe diferente não testado | baixa |
| G3 | não | manual não escrito | baixa |
