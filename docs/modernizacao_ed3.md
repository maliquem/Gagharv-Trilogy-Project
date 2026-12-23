# Modernização: ed3 (III, The White Witch)
Estado (2026-12-22): fase 1 feita; da fase 2, feitos: camadas e filtros por camada (A6, A12), texto em HD (A7, D8), histórico de falas (D7) e salvamento rápido (D3). A DLL abre o jogo sem o DVD na unidade, escondido e mudo, e chega à primeira fala. O exe não muda no disco.
Próximo passo: ela escolher a fonte pelas fotos de `docs/fotos_fonte/ed3/`; depois a ordem da seção 3. B1 a B4, B6 e janela visível: só com OK dela.

## 1. Como rodar
- Compilar: `sh runtime/build.sh ed3`, sempre pela fila. Sai `runtime/ed3/build/ddraw.dll`.
- A DLL fica ao lado de `Ed3_win.exe` na cópia de teste `work/dev/ed3`.
- Abrir, teclar e fotografar: `py -3 tools/play.py ed3 PASTA passos`. `GAG_OUT=2560x1440` simula a tela; `GAG_GAME_DIR` troca a cópia.
- Jogo já aberto: passo `vivo:ARQUIVO` e `tools/live.sh`.
- Autoteste sem jogo: `runtime/ed3/build/self_test.exe`.
- Camadas: `GAG_LAYERS=1` no `play.py`; cada `quadro:nome` deixa também `nome.layers.png` (verde = cenário, vermelho = sprite ou desconhecido, azul = interface), `.scenery.png` (mapa sem personagens), `.raw.png` (quadro do jogo) e `.plain.png` (mesma imagem sem os filtros).

## 2. Medido
- Título, menu inicial, abertura, primeira fala, controle do personagem, menu de campo, gravação e carregamento: vistos em foto no original.
- Batalha: início, menu de ação, turnos, vitória e experiência vistos em foto. Loja: compra, venda e troca abertas. O jogo não tem arquivo de vídeo.
- 640x480, 8 bits com paleta, uma tela de fundo e uma cópia (DirectDraw).
- Trava de velocidade: no mínimo 16 ms por quadro.
- Mapa: 0x418F60 desenha 33 x 21 blocos de 16 px (528x336) numa imagem própria (nº 2). Janela visível de 512x320.
- Cenário além da tela: 1 bloco de 16 px em cada direção, só para rolar. Em volta da janela há moldura pintada.
- Colocar um bloco: 0x440D10. Efeitos da tela: 25 objetos em 0x42DF90. Camadas: seção 2.1.
- O jogo escurece a imagem quando a janela perde o foco (WM_NCACTIVATE); a mensagem não chega ao jogo, porque travava em 0x4406C4.
- Placa de vídeo moderna não informa paleta: `GetDeviceCaps` responde 8 bits, senão trava em 0x423B42.
- Disco: a DLL cria uma unidade de DVD virtual que aponta para `work/discs/ed3`. A conferência do jogo roda inteira e lê o arquivo verdadeiro.
- `fsetup.dll`: o jogo só pede `GetUserPath`; a DLL responde com a pasta `user` da cópia. Nada é instalado no Windows.
- Saves e registro: o registro da DLL (`gagharv_runtime.log`, linhas "Writes:") só mostra a pasta da cópia.
- A DLL confere os bytes dos endereços antes de mexer; se não baterem, não toca em nada.
- Menu do título: o original não desenha fundo nele; a DLL não perde nada. Lido no executável, não visto sem a DLL: 0x424C35 a 0x424D1F só carrega dados e desenha a janela, que nasce opaca ([[0x4C56C0]] = 0 em 0x424CC6).
- Arte do título (DT13/0641 = 0xD281): só em 0x43157F, uma cena da abertura 0x433FA0, chamada só em 0x424DBD, ao escolher "começar do início". As imagens 1057 a 1094 também são da abertura (0x433C0A).

## 2.1 Camadas (`runtime/ed3/src/layers.cpp`)
- Imagens do jogo: 0x4B28E8 + 4n (0 = limpa, 1 = próxima tela, 2 = mapa 528x336); tela em 0x4B2B84. Trava 0x440C80, solta 0x440CE0, mostra 0x440990.
- 0x417FA0 escreve em [0x4B29FC] as 33x21 casas do mapa, ainda sem personagens. Chamado em 0x41960A (campo) e 0x419713 (batalha): a DLL copia a lista ali.
- 0x417D80 e 0x417E30 põem personagens; 0x418B00 compõe a casa em [0x4B28A8]; 0x418F60 desenha as casas mudadas.
- Casa com mais de uma peça: lista de peças de 28 bytes em [0x466C44], começo em 0x4665A8. Peça abaixo de 0x300 = mapa; de 0x300 em diante = personagem, monstro ou objeto.
- Área escurecida da batalha: marcas em [0x4B25DC], tabela de cores 0x4B945C. Peças: [0x4B25E4]. Rolagem: [[0x4C305C]] e [[0x4C3060]].
- Janelas: 0x426130, 10 chamadas. A DLL guarda os cantos de cada uma e só a conta enquanto os cantos continuam na tela.
- Personagem dentro de janela: 0x440DF0 (0x428D87) e 0x440DB0 (0x427D1C, ordem do grupo).
- Moldura: a imagem [0x4B20C8], comparada em volta da área do mapa (90% ou mais iguais).
- Cenário = ponto da tela igual ao mapa refeito sem personagens. O filtro do cenário lê só esse mapa refeito, então cor de sprite não entra nele.
- Interface = moldura e janelas. Personagem visto através de janela translúcida continua sprite.
- Desconhecido = sprite, sem filtro: efeitos, transições, abertura, mapa-múndi, ponteiro fora de janela, marca de posição e ícones de ação da batalha.
- Ícones de estado no painel de baixo contam como interface.
- Filtros: Nearest, Sharp pixels, Bicubic (Catmull-Rom), FSR 1 e, só no cenário, Bilinear. FSR 1 é MIT (AMD): `runtime/common/LICENSE-FSR1.txt` vai junto na distribuição. Os outros são código próprio do projeto.
- Imagem de fábrica: igual ponto a ponto à da DLL anterior em cenas paradas: campo e menu nos três tamanhos, submenu em 2560x1440.
- Custo dos filtros em tempo de quadro: não medido.
- Com os dois filtros em "Same as picture" (de fábrica) ou com o CRT ligado, a conta dos donos não roda; só fica a anotação das janelas e da lista do mapa.

## 2.2 Texto em HD (`runtime/ed3/src/text.cpp`, `runtime/common/hd_text.*`)
- O jogo continua desenhando a sua letra. A DLL anota os pontos que cada letra mudou, tira da imagem final as que ainda estão lá e desenha as mesmas em alta resolução.
- Objeto que escreve: 0x4291D0. Texto inteiro: 0x429350 (19 chamadas). Letra: 0x429AF0. Dígito: 0x4292F0. Número: 0x429970 e 0x429A40.
- Fala letra a letra: 0x42CB70, letra em 0x42CF46. Nome de quem fala: 0x42D0A0 e 0x42D185. Nome ou número no meio da fala: 0x42CE63.
- Letra japonesa: 0x429200, fonte do Windows. Fonte 8x16 do jogo: 0x44EE1C. Superfície aberta: 0x4CB0B4, largura da linha 0x4CB070.
- Fala: proporcional, cada letra depois da anterior; a linha nunca passa da coluna original.
- Listas: cada palavra começa na coluna do jogo; número mantém cada dígito na sua coluna. Palavra larga demais fica mais estreita.
- Letra apagada ou rolada: sai da lista e vale o que o jogo desenhou.
- Letra com uma janela por cima: a parte livre aparece em HD, cortada na borda da janela.
- Escurecimento: a cor vem da paleta do quadro.
- Dígitos: todos da mesma altura (recurso `lnum` da fonte); em Constantia e Sitka os de fábrica sobem e descem.
- Configuração: `[text] hd_text`, `text_font` (nome de fonte do Windows), `text_size` (0.8 a 1.1). No menu: página "Text".
- Continuam na letra original: "HP.", "Lv." e "VP." do painel (são imagem), a seta de página dos números, letras japonesas, nomes desenhados no mapa-múndi, narração da abertura (é imagem; também fica fora do histórico).
- `hd_text=0`: título igual ponto a ponto à DLL anterior; campo igual fora de uma pena animada, que também muda entre duas aberturas da mesma DLL.
- Custo por quadro: não medido.
- Não vistos em HD: menu de magia, subida de nível, escolha dentro de conversa.

## 2.3 Histórico de falas (`Menu::said_by`, `Menu::said`)
- Página "Dialogue" do menu do mod: quem falou e o texto, a mais nova embaixo. Setas, direcional, analógico ou roda do mouse.
- Guarda as 200 últimas falas desde que o jogo abriu; não vai para o save.
- Texto sem nome: fala nova quando o texto não continua o anterior na memória. Se a janela ainda tem nome (bit 2 em 0x74 do objeto da fala), vale o último nome.
- Fora do histórico: a caixa que explica itens e táticas (objeto 0x4B21F8, usado em 0x4290D4).

## 2.4 Salvamento rápido (`runtime/ed3/src/quick.cpp`)
- F5 grava, F9 carrega. Trocam-se na página "Controls", inclusive para botão do controle. F1 a F10 e F12 apertadas no campo: nada muda no jogo.
- Arquivo: `SAVEDATA\ED3QUICK.DAT`, ao lado dos saves; o jogo nunca abre esse nome.
- Conteúdo: os 0xA00 bytes de 0x4C43AC, os mesmos do save do jogo, sem a cifra. Soma e xor nos dois últimos, conferidos pela rotina do jogo (0x437550).
- Não chama 0x437730: ela também troca a cópia de "voltar ao último ponto" (0x4C5BFC).
- [0x4C3050] fica em 1 só na cópia gravada, como no save do jogo.
- Momento seguro: as duas chamadas ao menu do campo, 0x439C50 e 0x43B2B0 (função 0x411010). O jogo só chega ali parado numa casa, sem fala, menu nem batalha.
- Pedido que não chega ali em 500 ms: "You cannot save right now" ou "You cannot load right now", e nada muda.
- Carregar: a mesma sequência do "Load" do jogo (0x410E75), que recomeça o mapa com a exceção 0x442CD3.
- Gravação: arquivo `.tmp` novo, descarregado no disco, e só então a troca. Se falhar, o anterior fica.
- Conferido: save do menu e save rápido no mesmo lugar só diferem no sorteio (0x18), nas pessoas que andam e na soma.
- Visto em foto: gravar, andar, carregar; andando; depois de mudar de mapa; depois da batalha; recusa em fala, loja, menu, batalha e título; arquivo com byte a mais ou a menos; gravação que falha.
- O jogo já grava sozinho `ED3SD200.DAT` ao mudar de mapa. O automático em arquivos próprios é o D9.

## 2.5 Linhas de execução
- ed3: janela, teclas e desenho na mesma linha, medido. ed4: a janela em uma, teclas e desenho em outra, medido. ed5: não medido.
- Menu, imagem final, avisos e histórico: uma trava só, `g_screen` em `runtime/common/host.cpp`. Nunca segurar a trava ao mudar o tamanho da janela.
- Foto de teste: `WM_GAG_SHOT` só marca; o próximo quadro grava, na linha do desenho. Jogo parado: grava em 0,7 s.
- Temporizador da janela: pedir por `start_timer()`; só a linha da janela pode criar.

## 3. Plano da fase 2
- 1º: separar mapa, sprites e interface (A12): feito em 2026-12-22.
- 2º: salvamento rápido (D3): feito em 2026-12-22.
- 3º: texto em HD (A7, D7, D8): feito em 2026-12-22; falta a escolha da fonte por ela.
- 4º: mais cenário nas laterais (A4) e Smooth Motion (B5): os itens mais difíceis deste jogo.
- Tela larga: redesenhar o mapa em imagem maior, trocando os limites 33 e 21 e o tamanho da imagem nº 2. A moldura e os painéis têm de ser reposicionados.
- Conferir se objetos, gatilhos e personagens além de 512 px já são calculados; não medido.
- Por último: controle real, menu com a cara do jogo (D5), manual.

## 4. Régua (`C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`)
| item | estado | prova ou motivo | dificuldade |
|---|---|---|---|
| A1 | não provado | fotos do quadro final em 1920x1080, 2560x1440 e 3840x2160 (simuladas), imagem inteira e sem esticar; faltam 720p, 16:10, 21:9, 32:9 e 4:3 | baixa |
| A2 | não provado | código vem da base (`game_window.h`: DPI, sem borda, Alt+Enter, segundo monitor); não aberto em janela visível | baixa |
| A3 | não provado | menu do mod muda janela e tela cheia com o jogo aberto; não fotografado | baixa |
| A4 | não | medido: só 1 bloco de 16 px além da janela de 512x320; exige aumentar a imagem do mapa e refazer a moldura | alta |
| A5 | não provado | preto liso de fábrica; o desfoque opcional vem da base | baixa |
| A6 | sim | fotos com e sem filtro em 1920x1080, 2560x1440 e 3840x2160 (simuladas): só cenário e interface mudam, 0 pontos de sprite alterados; desligado de fábrica | alta |
| A7 | não provado, falta a escolha da fonte por ela | letra na resolução da tela, vista em fala, loja, menus, equipamento, itens, livro, mapa, gravação, batalha e painel em 1920x1080, e parte em 2560x1440 e 3840x2160 (simuladas); três fontes em `docs/fotos_fonte/ed3/`; limites na seção 2.2 | média |
| A8 | não provado | a imagem inteira cresce com a tela, então a interface não encolhe; conferir quando houver tela larga | baixa |
| A10 | não provado | passo de cor pronto na base; sem foto neste jogo | baixa |
| A11 | não provado | CRT Lottes pronto na base; sem foto neste jogo | baixa |
| A12 | sim | dois seletores no menu (Scenery filter, Interface filter) e três modos de ampliar; casa, vila, fala, menus e batalha com 0 pontos de sprite alterados; autoteste com quadro sintético cobre todas as combinações; não vistos: loja, magias, mapas de meio e fim de jogo | alta |
| A13 | não | a base não tem saída HDR | média |
| A14 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A15 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A16 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A17 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A18 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A19 | não | molduras não feitas | baixa |
| A20 | não | zoom do mapa não feito; as camadas de que ele depende estão prontas | média |
| A21 | não | depende de amostra aprovada por ela | média |
| A22 | não provado | predefinições do CRT prontas na base; sem foto neste jogo | baixa |
| B1 | não provado, aguarda OK dela | - | média |
| B2 | não provado, aguarda OK dela | - | média |
| B3 | não provado, aguarda OK dela | - | baixa |
| B4 | não provado, aguarda OK dela | - | baixa |
| B5 | não | a lista de desenho dá as posições dos objetos; falta desenhar as posições intermediárias | alta |
| B6 | não provado, aguarda OK dela | - | média |
| C1 | não provado | Xbox por XInput e controles da Sony por mensagens da janela, da base; não ligado neste jogo com controle real | baixa |
| C2 | não provado | os botões viram as teclas do jogo; falta percorrer tudo só no controle | média |
| C3 | não provado | da base; sem teste neste jogo | baixa |
| C4 | não provado | "Quick save" trocada de F5 para Q pelo menu, em foto: Q grava, F5 deixa de gravar; as outras teclas e o controle sem teste | baixa |
| C5 | não | o jogo não mostra botões do controle | média |
| C6 | não provado | zona morta e velocidade do ponteiro no menu; o jogo não usa vibração | baixa |
| C7 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| D1 | não provado | menu em inglês aberto em foto com 4 páginas (General, Colors, Old TV, Controls); controle e mouse não testados | baixa |
| D2 | não provado | ajustes guardados pelo menu, visto em foto; falta abrir o jogo com arquivo estragado | baixa |
| D3 | sim | F5 e F9, arquivo separado, só no campo; igual ao save do jogo byte a byte fora do que muda sozinho; falha e arquivo estragado vistos; autoteste da troca de arquivo | alta |
| D4 | não | trava de 16 ms por quadro achada; falta acelerar só batalha e fala sem mexer na música | média |
| D5 | não | falta o tema com as figuras do jogo (`menu_theme.h`) | média |
| D6 | não provado | Home reservada para o menu; F1 livre no campo, visto em foto | baixa |
| D7 | não provado | página "Dialogue" no menu do mod: loja com nome e texto em 1920x1080 e 1280x720, rolagem por teclado e a página aberta pelo controle simulado, em foto; roda do mouse, direcional nesta página, controle real, conversa com duas pessoas e texto sem nome sem teste | média |
| D8 | não provado | tamanho de 80% a 110% no menu, sem refazer linhas nem páginas, então mais que isso não cabe; velocidade do texto é a do menu System do jogo | alta |
| D9 | não | o D3, de que ele depende, está pronto | alta |
| D10 | não | perfis não feitos | baixa |
| D11 | não provado | o jogo já tem ajuste de BGM no menu Outros; volumes separados e silêncio fora da janela não conferidos | média |
| D12 | não provado | foto do quadro existe para teste; a DLL já sabe quais pontos são interface; falta desenhar o que está atrás dela | média |
| E1 | não provado | a base recria o vídeo quando o dispositivo se perde; sem teste neste jogo | média |
| E2 | não provado | só há Windows 11 e uma placa neste PC | - |
| E3 | não provado | os testes rodam em pasta com espaços; faltam acento, só leitura e outros idiomas do Windows | média |
| E4 | não provado | gravou e carregou nas cópias; saves e teclas reais dela não usados; saída no meio da gravação não testada | média |
| E5 | não provado | o X da janela encerrou com código 0, com o menu do mod aberto ou fechado; Alt+F4 e saída pelo menu do jogo não testados | baixa |
| E6 | não provado | registro em `gagharv_runtime.log` e aviso de falha da base; falha não provocada | baixa |
| E7 | não provado | não testado pela Steam | baixa |
| F1 | não | título, fala, menus, loja, livro, mapa, gravar, carregar e uma batalha até o fim vistos por roteiro; faltam magia, subida de nível e o resto do jogo | média |
| F2 | não | sem saves de meio e fim | média |
| F3 | não | vídeos e finais não abertos; legendas são da tradução | alta |
| G1 | não provado | instalador é de outra etapa (`tools/install.py`, de outro agente) | média |
| G2 | não provado | a DLL confere os bytes do exe antes de mexer; exe diferente não testado | baixa |
| G3 | não | manual não escrito | baixa |
