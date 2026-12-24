# Modernização: ed3 (III, The White Witch)
Estado (2026-12-23): fase 1 feita; da fase 2, feitos: camadas e filtros por camada (A6, A12), texto em HD (A7, D8), histórico de falas (D7), salvamento rápido (D3), acelerar (D4), salvamento automático (D9), foto (D12), tema (D5), perfis (D10), volumes e silêncio (D11) e Smooth motion (B5, falta ela aprovar a velocidade). Percurso em inglês dos capítulos 0 a 8 e do final por saves montados: sem travar (seção 2.15). A DLL abre o jogo sem o DVD na unidade, escondido e mudo, e chega à primeira fala. O exe não muda no disco.
Decisão dela, 2026-12-23: de fábrica, a letra original do jogo e o perfil Maximum; a letra em HD fica como opção desligada, em Sitka Text.
Próximo passo: ela dizer se o andar em 64 ms por casa agrada; traduzir as faixas dos mapas de fim de capítulo (seção 2.15); depois a ordem da seção 3. B1 a B4, B6 e janela visível: só com OK dela.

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
- Com os dois filtros em "Same as picture" (perfil Original) ou com o CRT ligado, a conta dos donos não roda; só fica a anotação das janelas e da lista do mapa.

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
- De fábrica desligado (`hd_text=0`), com `text_font=Sitka Text`: decisão dela, 2026-12-23.
- Um ponto debaixo da letra só copia o vizinho quando metade ou mais do fundo da letra mudou. Antes bastava um ponto, e a moldura de uma escolha deixava pontinhos acima do "Y" de "Yes" e nas linhas das lojas do IV (`ground()` em `take_letters`).
- Configuração: `[text] hd_text`, `text_font` (nome de fonte do Windows), `text_size` (0.8 a 1.1). No menu: página "Text".
- Continuam na letra original: a seta de página dos números, letras japonesas, nomes desenhados no mapa-múndi, narração da abertura (é imagem; também fica fora do histórico).
- `hd_text=0`: título igual ponto a ponto à DLL anterior; campo igual fora de uma pena animada, que também muda entre duas aberturas da mesma DLL.
- Custo por quadro: não medido.
- Magia (lista e descrição), vitória, experiência e subida de nível: vistos em foto.
- Não vistos em HD: magia lançada em batalha, escolha dentro de conversa.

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
- O jogo já grava sozinho `ED3SD200.DAT` ao mudar de mapa. O automático em arquivos próprios: seção 2.7.

## 2.5 Linhas de execução
- ed3: janela, teclas e desenho na mesma linha, medido. ed4: a janela em uma, teclas e desenho em outra, medido. ed5: não medido.
- Menu, imagem final, avisos e histórico: uma trava só, `g_screen` em `runtime/common/host.cpp`. Nunca segurar a trava ao mudar o tamanho da janela.
- Foto de teste: `WM_GAG_SHOT` só marca; o próximo quadro grava, na linha do desenho. Jogo parado: grava em 0,7 s.
- Temporizador da janela: pedir por `start_timer()`; só a linha da janela pode criar.

## 2.6 Acelerar (D4)
- Tab ou RB: segura ou liga/desliga, 2x ou 3x (`[game] fast_speed`, `fast_key`; página "Game"). De fábrica: segurar, 2x.
- Aviso na tela: "» 2x" no canto, só quando está valendo.
- O relógio que o jogo lê (`timeGetTime`) anda mais depressa e nunca volta (`GameClock` em `runtime_util.h`). Nenhum passo da lógica é pulado; imagem sem tempo de aparecer não é mostrada (seção 2.14).
- Vale: batalha e fala, e só (decisão dela, D4: sem mexer em história, vídeo e música). Não vale: cena sem fala, andar, menus, listas, escolhas e abertura (`may_hurry` em `quick.cpp`).
- Espera pelo fim de uma música: só há uma dentro de batalha ou fala, na entrada da batalha (0x401C2F); nela o relógio volta a 1x. Os comandos 1B e 1C do roteiro correm sempre com a fala fechada: o modo de fala só existe dentro de 0x42C650.
- Medido em 2026-12-23 com 3x pelo relógio do jogo: cena sem fala 1,00x; caixa de música em 7030 (comando 1C) 1x durante os 18 s de espera; lista, escolha e andar 1,0x.
- Medido pela lógica em 2026-12-23: fala 48,1, 24,1 e 16,1 ms por letra em 1x, 2x e 3x; batalha 64,0, 32,0 e 21,3 ms por movimento (seção 2.14).
- Defeito consertado em 2026-12-23: o relógio ia a 3x, mas a batalha não. Com "Fixed Speed" ligado, 43,5, 23,4 e 17,9 ms por passo (1,9x e 2,4x); com ele desligado, quase nenhuma diferença.
- Música: usa outro relógio (`timeSetEvent` e `GetTickCount`), lido no executável. O sumiço de 300 ms da música (0x41B33D) fica mais curto.
- Música medida em 2026-12-24, numa batalha, com 3x: com o botão, relógio do jogo 3,00x e música 1,0001x (39 s); sem ele, 0,9996x (62 s). Medida: o trecho que toca no DirectSound, achado no WAV, contra o relógio real; frequência não muda. Música em MIDI (opção do jogo) não medida; ninguém ouviu. Medidor: `work/guardado/musica`.

## 2.7 Salvamento automático (D9)
- Ao trocar de mapa, na mesma hora em que o jogo grava o dele (chamada 0x439A61).
- Arquivos: `SAVEDATA\GAGAUTO1.DAT` a `GAGAUTO5.DAT`, em rodízio; o mais velho ou estragado sai. O jogo nunca abre esses nomes.
- F9 aceito na chegada a um mapa: o automático daquela chegada não é gravado (antes gravava o estado recém-carregado e tirava o mais antigo). Provado no jogo em 2026-12-23, pedido posto na memória da DLL: 3 de 3.
- Conteúdo: marca, soma, data, lugar, foto de 160x120 e os 0xA00 bytes do estado.
- Gravado em outra linha de execução, por `.tmp` e troca.
- Página "Saves": liga, desliga e carrega (Enter duas vezes). Mesmas condições do F9; do título não carrega.
- Visto em foto: página vazia, com 4 saves, confirmação, 640x480 e 3840x2160; carga feita; recusa durante fala.

## 2.8 Foto (D12)
- F12: a imagem como está na tela. F8: só o mapa e os personagens, 1152x720 em tela de 1080 linhas e 2304x1440 em 2160.
- Pasta: `Imagens\The Legend of Heroes III`. Nos testes: `photos` ao lado do jogo.
- Sem interface: usa o mapa guardado atrás das janelas e repõe os personagens inteiros; o ponteiro sai.
- Fora do campo e da batalha, F8 não tem mapa para mostrar.
- Fica na foto: a barra de vida sob o personagem na batalha.
- Espera do jogo por foto, medida: 1 a 4 ms em 1920x1080, 1 a 6 ms em 3840x2160. Antes da leitura em outra linha eram 57 ms.

## 2.9 Tema do menu (D5, `runtime/ed3/src/theme.cpp`)
- Moldura: 24x28 pontos em 0x4B3234. Ponteiro: a mão nº 8 da tabela 0x4B35C0. Cores: a paleta do momento.
- Tudo é lido da memória do jogo ao abrir o menu; nada do jogo está no repositório.
- Só vale a paleta da interface (cores 0xF7 e 0xFA conferidas; iguais no título, campo, menu e batalha). Vídeo da abertura, tela escura ou imagem ainda não lida: fica o tema anterior, ou o simples.
- Fonte Palatino Linotype. O fundo deixa ver um pouco do jogo, como as janelas dele.
- Visto em foto: título, campo e fala; 640x480, 1024x768, 1280x720, 1920x1080, 1920x1200, 2560x1080, 3840x1080 e 3840x2160; tecla em espera, saves e histórico.

## 2.10 Perfis (D10)
- Primeira linha da página "General": Original, Recommended, Maximum. "Your own" quando os ajustes não batem com nenhum.
- Original: sem filtro, laterais pretas, sem CRT, sem cor.
- Recommended: Smooth motion e cenário em "Sharp pixels"; interface igual à imagem.
- Maximum: Smooth motion, "FSR 1" no cenário e na interface; sprites sem filtro. É o de fábrica: decisão dela, 2026-12-23.
- FSR 1 sobre a letra original, em 1920x1080, contra a mesma imagem sem filtro: a área da letra muda de -6% a +5% e o brilho até 2 em 255; nas fotos ampliadas, sem halo e sem borrão. Em 640x480 o filtro não faz nada.
- Trocar de perfil só mexe na imagem e no Smooth motion. A letra em HD, teclas, janela, velocidade e saves ficam.
- O perfil não é guardado: sai da comparação dos ajustes. De fábrica o jogo abre em "Maximum".

## 2.11 Rótulos do painel
- "HP.", "Lv." e "VP." são parte da imagem [0x4B2488]. Com texto em HD, a DLL apaga os pontos e escreve por cima (`draw_labels` em `text.cpp`).
- Começo de cada pessoa: x = 20, 153, 298 e 431.
- O ponto aparece nos três: se a letra não cabe nos pontos da imagem, a DLL a estreita.
- No mapa do mundo a imagem do painel dá lugar à do mapa; a DLL guarda o desenho dos rótulos da primeira vez que os vê.
- Caixa do nome no mapa do mundo (0x425510): feita de peças de 2 letras; com número ímpar ("Ragpick") faltava uma peça. A DLL arredonda para cima.
- "---" sai com três traços separados.

## 2.12 Molduras (A19) e zoom (A20): não feitos
- A20, afastar: a imagem do mapa tem 528x336 e a janela mostra 512x320. Só há 16 pontos a mais; exigiria aumentar a imagem do mapa e refazer a moldura.
- A20, aproximar: a imagem existe, mas cliques, letras em HD, janelas e ponteiro teriam de ser convertidos à parte. Não é pequeno.
- A19: a moldura do jogo já ocupa a tela 4:3 inteira e não há imagem dele para as laterais. Precisa de arte nova, aprovada por ela. O desfoque já existe como opção.

## 2.13 Save de teste
- Pessoa n (0 a 3), a partir de 0x950 + 0x20n: +2 e +4 vida, +7 nível, +0xE magias sabidas (bits), +0x10 experiência, +0x14 lista de magia (0x10 ou 0x20; 0 = sem magia).
- 0x90C arma, 0x910 roupa, 0x914 acessório, 0x918 MP: 1 byte por pessoa. Número que não existe: o ataque nunca acerta.
- Experiência para o nível seguinte: tabela 0x456DFC (20, 50, 87, 134...).
- O save é a memória 0x4C43AC a 0x4C4DAB: +0x0E mapa, +0x10 capítulo (0 a 8), +0x11 país (0 Pholthia, 1 Menarth, 2 Chanom, 3 Ambisch, 4 Udor, 5 Oldos, 6 e 7 Phenthe, 8 Ghidona), +0x1A 0 = chegada nova (o roteiro de entrada do mapa roda), +0x830 flags, 1 bit cada.
- Flags 0 a 63 são do mapa ou da cena e zeram na entrada; as da história começam em 128.
- Altura do chão: casa do mapa (u16, 128 por linha, entrada da 1ª palavra do cabeçalho) & 63, mais 1. Vai em +2 e +6 a +9 da pessoa. Conferido com as pessoas de todos os mapas.
- Julio some em parte do terreno (item fechado em 2026-12-23): é o relevo do original. A casa ao sul é mais alta (0x0B contra 6) e o desenho dela cobre quem está atrás; o capim alto faz o mesmo. Igual com a DLL anterior às camadas e chegando a pé pela vila. Não é defeito.
- `ED3QUICK.DAT` não é cifrado: os mesmos 0xA00 bytes, com soma e xor no fim. Trocar o arquivo e apertar F9 leva a qualquer mapa sem reabrir o jogo.
- Pessoa no grupo: byte 0x950 + 0x20n = 0x10 + n. Sem o 0x10 em Chris e nos outros, o jogo não redesenha os números deles na batalha (0x43E613); erro do save montado, não do jogo nem da DLL.
- Montador e percurso: `work/guardado/runtime/ed3_texto/viagem.py PASTA LISTA MINUTOS` (retoma por `feitas.txt`).

## 2.14 Smooth motion (B5)
- O jogo desenha cada casa de 16 pontos em 1, 2, 4 ou 8 passos: opção "Detail" dele (Rough, Fair, Normal, Smooth), valor em [0x4C439C]. De fábrica: 4.
- Ritmo do original, lido no executável: depois de cada imagem o jogo troca a página (`Flip`, 0x440B79) e espera a tela terminar (`GetFlipStatus`, 0x440C2A). A 60 Hz são 16,7 ms por imagem, 4 imagens por casa: 67 ms.
- "Fixed Speed" (Other > System; bit 2 de [[0x4C4388]], ligado = bit apagado) troca essa espera por 16 ms do relógio do jogo (próxima hora em 0x4CB0BC), só no campo e na batalha: 64 ms por casa.
- Defeito nosso, consertado em 2026-12-23: a DLL responde ao `Flip` na hora. Com "Fixed Speed" desligado, campo e batalha corriam tão depressa quanto o computador desenhava.
- Os números antigos estavam errados por isso: 9,5 a 37 ms por casa sem Smooth motion eram o tempo do desenho, e os 32 ms do Smooth motion eram a média deles. Nenhum era a velocidade do jogo.
- Hoje (`runtime/ed3/src/motion.cpp`): cada imagem dura 16 ms do relógio do jogo em todas as telas, com "Fixed Speed" ligado ou desligado. A hora é contada da anterior, então o tempo do desenho é descontado.
- Atrasou uma imagem inteira: ela não é mostrada (`skip_frame`); a última de cada movimento sempre é.
- "Detail" em 1 ou 2 passos: 64 ms por casa também (a espera do jogo, de 56 ou 24 ms, arredondada como a tela fazia): medido, 64,1 ms. Em 8 passos sem Smooth motion: 128 ms, medido; a 60 Hz o original também dobra (8 imagens).
- "Smooth motion", na página "Game": sempre 8 passos de 2 pontos, um a cada 8 ms; a mesma casa em 64 ms.
- Só o andar troca o número de passos (`choose_steps`). Desligar o Smooth motion no meio de uma batalha ou cena deixa 8 passos até a pessoa andar; eles continuam em 8 ms cada (`short_steps` em `runtime/ed3/src/pace.h`).
- Defeito nosso, consertado em 2026-12-23: nesse caso cada passo durava 16 ms. Medido na mesma luta de 4014, ligado, desligado e ligado no meio, 97 movimentos por trecho: antes 64,0, 128,0 e 64,0 ms por movimento; depois 64,0 nos três. Na ordem contrária: 64,0 sempre.
- Numa cena o defeito não foi medido: o laço dela (0x41A250) usa a mesma conta que o da batalha (0x41A320), lido no executável.
- A conta do ritmo fica em `pace.h`, sem o jogo, e `check_pace` do autoteste a confere. Com a regra antiga o teste falha.
- Nada é inventado nem misturado: são as posições que o jogo já sabe desenhar. Sem borrão e sem atraso a mais.
- Medido no campo em 2026-12-23, PC cheio, 24 a 26 casas em cada caso, em 1x, pela memória do jogo: 64,0 ms nos quatro casos ("Fixed Speed" ligado e desligado, Smooth motion ligado e desligado), entre 61,5 e 65,9. Com o acelerar em 3x: 64,0 e 64,1, porque andar não acelera.
- Medido na batalha 4014, a mesma luta reposta na memória: 1200 movimentos em 76,8 s nos quatro casos de 1x; 38,4 s em 2x; 25,6 s em 3x. Com 300 movimentos, os 12 casos em duas voltas: 19,2, 9,6 e 6,4 s. Prova de que é a mesma: depois de 900 movimentos (57,6, 28,8 e 19,2 s) a vida do grupo e dos inimigos é igual em sete casos.
- Outras telas que trocavam por `Flip`: título e abertura (telas 3 e 4), que não têm a espera do "Fixed Speed"; os créditos também são tela 3. Agora esperam 16 ms também, mas quem manda nelas é a espera do próprio jogo: título 48,0 ms por imagem, abertura 73,3 a 73,6 ms e 57,4 ms. A abertura inteira continua em 7 min 29 s.
- Menu do campo e fala: 48,0 ms por imagem; campo parado: 16,0 ms. Créditos não medidos.
- `WaitForVerticalBlank` (sete chamadas) só acompanha escurecer e clarear, que têm hora própria (0x43EB40): nada a consertar.
- **A decidir por ela:** se o andar em 64 ms por casa agrada. É a velocidade do original a 60 Hz; outro tempo é um número só, `kPicture`.
- Não conferido: o jogo sem a DLL não foi aberto, porque mudaria o modo do monitor dela; a velocidade do original foi lida no executável.
- Desligada em Original; ligada em Recommended e Maximum. De fábrica: ligada.
- Não medido: desempenho real e janela visível.

## 2.15 Percurso em inglês com texto em HD (F1, F2), 2026-12-23
- Feito em 1920x1080 por saves montados, um por mapa, e não por uma partida corrida. Fotos apagadas em 2026-12-23 (OK dela); listas `l1.txt` a `l14.txt` em `work/guardado/runtime/ed3_texto`.
- Visto sem travar, sem corte, sem página perdida e sem letra original onde devia ser HD: conversas e lojas nos capítulos 0 a 8, hospedagem, capela, cando, mapa do mundo, uma batalha comum em cada um dos 8 países, derrota ("You were defeated.", e a batalha recomeça).
- Visto também: passagens do capítulo 0 ao 7, cenas do último capítulo, final, narração e créditos até "Special Thanks".
- Consertado no percurso: rótulos do painel em letra original e caixa do nome no mapa do mundo (seção 2.11).
- Falta traduzir, é imagem: faixa de baixo dos mapas de fim de capítulo ("第五章「わかたれた湖」おわり", "次章「動きだす予言」" e as dos outros capítulos). Não está em `traducao/ed3/imagens.tsv`. Fotos `v2/cena005c_*`, `cena1068_*`, `cena2068_*`, `cena3063_*`, `cena4076_*`, `cena5070_*`, `cena6065_*`.
- Já listado em `imagens.tsv` e ainda em japonês ou em grafia antiga na cópia de teste: nomes nesses mapas, nomes do mapa do mundo, narração do final e créditos.
- Batalhas saem de gatilhos fixos do mapa (comandos 0x30 e 0x5B do roteiro). Chefes por comando: 8050 (música 78), 8059 (79, o último), 4014 (151 e 111), 0055 (67), 2078 (111). 8019 é batalha comum.
- Chefes vistos em 2026-12-23, começo, rodadas e vitória, com textos em HD e sem travar: ratos (0055), Bazeller (2078), Kazim e Gil Bazeller (4014, dois gatilhos), Levas (8050) e Queen Isabel (8059).
- A vitória foi provocada: depois de 12 rodadas os inimigos são derrubados na memória, como faz a rotina de morte do jogo (0x40C870). O grupo do save montado não acertava os golpes.
- Como começam: 4014 gatilho 3 com `842=00 843=08`, gatilho 4 com `842=60 843=08`; 8050 com +0x835 = 0x1E e Julio em (1F,30); 8059 com +0x835 = 0x20 e Julio em (3D,22), o byte mudado com o jogo aberto; 2078 atravessando a coluna 67.
- Inimigo n na batalha: 0x4C4DAC + 0x80n; +2 vida, +4 máxima. Vivos: byte em [0x4C3014].
- Cartas de Dice (201a, 203b) vistas em 2026-12-23: compra de moedas, regras, três partidas, ganhar e perder. O contador traz "枚" em imagem, que não está em `imagens.tsv`.
- Roleta: só assunto de conversa; o roteiro não tem jogo de roleta (203b é o único e é vinte e um).
- Créditos vistos até "Fin".
- Conversa da sorte de Dice (2018, pessoa 10) vista em 2026-12-23: falas, a lista das quatro escolhas e a resposta a "Go with cards", sem corte. O save montado travava por ter a flag 0 ligada (cena em curso): usar `830=be 840=01`.

## 2.16 Som (D11), 2026-12-23
- Página "Sound" no menu do mod: "Volume of the music", "Volume of the effects" e "Behind other windows" (Silent de fábrica, ou Still heard). Código em `runtime/common/sound.cpp`.
- Música = o bloco de som sem DSBCAPS_STATIC (`Game.music` em `game.cpp`); o resto é efeito. Os volumes do próprio jogo continuam valendo e somam.
- Conferido: autoteste em DirectSound real; no jogo o registro mostra um só bloco de música (423360 bytes). Página vista em 640x480, 800x600, 1024x768, 1280x720 e 1920x1080.
- MIDI: o jogo também toca por MIDI (MCI, `MIDI\*GM.MID`), se a pessoa escolher; de fábrica é WAVE. Volume medido no mudo em 2026-12-23, pico da saída: 0,5688 em 100%, 0,1415 em 25% e 0 em 0.
- Não conferido: ninguém ouviu; o silêncio atrás de outra janela só no autoteste.

## 2.17 Controle, mouse e falhas, 2026-12-23
- Tudo com controle simulado (`GAG_PAD`) e cliques mandados à janela escondida; controle real não ligado.
- Só no controle: título, "New Game" até as falas do prólogo, "Continue", fala, menu do campo com todas as páginas, loja, gravação, batalha do Kazim e as nove páginas do menu do mod.
- Abertura do novo jogo (0x433FA0), medida inteira em 2026-12-23: 7 min 29 s (448,8 s com o ritmo de 16 ms por imagem; 449,1 s antes). Enter, Esc, Espaço, os dois cliques, A, B, Start, Tab, Z, baixo e F1, um a cada 6 s até o fim: nada pula, nada acelera.
- O original também não a pula por tecla: lido no executável, porque a cópia sem a DLL mudaria o modo do monitor dela. As cenas não leem teclado nem mouse.
- O único salto (exceção 0x23456789, de 0x44115F) vem de voltar à janela depois de perder o foco: efeito colateral da tela cheia de 640x480. A DLL esconde a perda de foco, e por isso ele não acontece.
- Não acelera de propósito: as cenas esperam 63 momentos da música (0x402120, em centésimos de segundo, o último em 44450).
- **A decidir por ela:** se quer um jeito de pular a abertura. O jogo já tem o caminho pronto (a mesma exceção).
- Compra até o fim e carregar pela lista, só no controle (2026-12-23): 80 pia a menos, "You can have that for 80 pia."; save do slot 2 aberto e o personagem anda.
- Fechar o menu do mod no campo com B ou com Back+Start: o menu do jogo não abre (3 de 3 com cada um, na `main` de 2026-12-23). Antes, com B, abria.
- Mouse no menu do mod: abas, setas, barras (clique e arrasto), linhas, troca de tecla, Delete, Reset, saves e X mudaram o arquivo como esperado. Histórico: roda e direcional vão até as duas pontas.
- Desligar e ligar o controle no meio: o teclado segue e o controle volta.
- Placa de vídeo perdida de propósito, no campo e com o menu aberto: imagem volta igual, com letras em HD (autoteste e jogo).
- Pasta `José coração`: abre, grava, carrega e fotografa. Pasta sem permissão de escrita: joga e salva; o menu avisa que as escolhas não puderam ser gravadas.
- O registro diz o mapa a cada começo de mapa ("Map 4014", em hexadecimal), para uma queda dizer o lugar. Gancho em 0x43ECE1, e não em `new_map`: por ali não passam F9, "Continue" nem as trocas dentro de cena. Visto em 2026-12-23: "Continue", F9 e porta de 0009 para 0000.
- Falha provocada: linha "UNHANDLED EXCEPTION" com endereço e registradores em `gagharv_runtime.log`. O aviso na tela não aparece no modo escondido.
- Exe com um byte trocado: a DLL não muda nada no jogo e as funções do Windows seguem as originais; só cria o registro e avisa numa caixa (2026-12-23).

## 3. Plano da fase 2
- 1º: separar mapa, sprites e interface (A12): feito em 2026-12-22.
- 2º: salvamento rápido (D3): feito em 2026-12-22.
- 3º: texto em HD (A7, D7, D8): feito em 2026-12-22; de fábrica desligado, decisão dela.
- 4º: Smooth motion (B5): feito em 2026-12-23.
- Por último: controle real, manual.

## 4. Régua (`C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`)
| item | estado | prova ou motivo | dificuldade |
|---|---|---|---|
| A1 | sim | imagem inteira e sem esticar em 1280x720, 1920x1080, 1920x1200, 2560x1080, 2560x1440, 3840x1080, 3840x2160 e 1024x768 (simuladas), com e sem menu | baixa |
| A2 | não provado | código vem da base (`game_window.h`: DPI, sem borda, Alt+Enter, segundo monitor); não aberto em janela visível | baixa |
| A3 | sim | janela, tela cheia e três tamanhos trocados com o jogo aberto, por F11 e pelo menu, em área de trabalho invisível: 1280x720, 3840x2160, 1440x1080, 1600x900 | baixa |
| A4 | não se aplica: decisão dela, 2026-12-22 | ela escolheu laterais pretas, com desfoque como opção; medido antes: só há 1 bloco de 16 px além da janela de 512x320 | - |
| A5 | sim | preto de fábrica e desfoque como opção, em foto | baixa |
| A6 | sim | fotos com e sem filtro em 1920x1080, 2560x1440 e 3840x2160 (simuladas): só cenário e interface mudam, 0 pontos de sprite alterados; FSR 1 de fábrica nos dois | alta |
| A7 | sim, como opção: ela escolheu a letra original de fábrica, 2026-12-23 | letra na resolução da tela, vista em fala, loja, menus, equipamento, itens, livro, mapa, gravação, batalha e painel em 1920x1080, e parte em 2560x1440 e 3840x2160 (simuladas); três fontes em `docs/fotos_fonte/ed3/`; limites na seção 2.2 | média |
| A8 | não provado | a imagem inteira cresce com a tela, então a interface não encolhe; conferir quando houver tela larga | baixa |
| A10 | sim | neutra: só muda onde há gente animada; brilho e gama mudam a imagem, em foto | baixa |
| A11 | sim | CRT Lottes com o mesmo aspecto em 1920x1080, 2560x1440 e 3840x2160 (simuladas), em foto | baixa |
| A12 | sim | dois seletores no menu (Scenery filter, Interface filter) e três modos de ampliar; casa, vila, fala, menus e batalha com 0 pontos de sprite alterados; autoteste com quadro sintético cobre todas as combinações; não vistos: loja, magias, mapas de meio e fim de jogo | alta |
| A13 | não provado, falta monitor HDR | "HDR output" e "White of the game in HDR" (80 a 480 nits, de fábrica 200), na página "Colors"; desligada de fábrica e só oferecida com o HDR do Windows ligado no monitor da janela. Autoteste: preto, branco, cinza e milhares de pontos com a luz certa (erro abaixo de 0,5%); sem HDR ou desligada, nenhum ponto muda; a foto é sempre a mesma. No jogo, quadros iguais aos da DLL de antes (2026-12-23). A imagem em HDR não foi vista | média |
| A14 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A15 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A16 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A17 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A18 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A19 | não | medido: seção 2.12; precisa de arte nova aprovada por ela | média |
| A20 | não | medido: seção 2.12; não é pequeno | alta |
| A21 | não | depende de amostra aprovada por ela | média |
| A22 | sim | TV, monitor de PC e fliperama no menu, em foto; trocar de tipo não apaga valor mudado pela pessoa | baixa |
| B1 | não provado, aguarda OK dela | - | média |
| B2 | não provado, aguarda OK dela | - | média |
| B3 | não provado, aguarda OK dela | - | baixa |
| B4 | não provado, aguarda OK dela | - | baixa |
| B5 | não provado, aguarda ela | passos iguais, casa em 64 ms com e sem Smooth motion, como o original a 60 Hz (seção 2.14); janela visível não medida | alta |
| B6 | não provado, aguarda OK dela | - | média |
| C1 | não provado | Xbox por XInput e controles da Sony por mensagens da janela, da base; não ligado neste jogo com controle real | baixa |
| C2 | sim | controle simulado: título, novo jogo, fala, loja (compra e saída), menus, gravar, lista de carregar, "Continue", batalha e menu do mod (seção 2.17); comprar até o fim e carregar pela lista também | média |
| C3 | sim | controle simulado desligado e ligado no meio, o teclado segue (seção 2.17); controle real não ligado | baixa |
| C4 | sim | "Quick save" de F5 para Q pelo menu; X do controle dado a "Cancel" só pelo controle e usado no campo, em foto; mouse troca, limpa e volta ao de fábrica | baixa |
| C5 | sim | nenhum texto do jogo manda apertar tecla (busca nas falas; só a piada "Press any key" do mapa 6061); o menu mostra A/B/RT no Xbox, Cross/Circle/R2 no da Sony, vistos em foto com controle simulado | média |
| C6 | não provado | zona morta e velocidade do ponteiro no menu; o jogo não usa vibração | baixa |
| C7 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| D1 | sim | todas as páginas por teclado, controle simulado e mouse (seção 2.17); controle real não ligado | baixa |
| D2 | sim | ajustes guardados pelo menu; arquivo com lixo e arquivo cortado no meio abrem com os valores de fábrica no que falta; autoteste | baixa |
| D3 | sim | F5 e F9, arquivo separado, só no campo; igual ao save do jogo byte a byte fora do que muda sozinho; falha e arquivo estragado vistos; autoteste da troca de arquivo | alta |
| D4 | sim | seção 2.6; velocidade medida pela lógica: 2,0x e 3,0x na fala e na batalha; música medida: não acelera; não ouvida | média |
| D5 | sim | seção 2.9; ao lado das janelas do jogo em foto; aprovação dela pendente | média |
| D6 | sim | Home, F1 e Back+Start abrem e fecham; sem a DLL usar F1, a tecla não muda um ponto no título, no campo e no menu (fotos comparadas, 2026-12-23) | baixa |
| D7 | sim | página "Dialogue": loja e cena com cinco pessoas, com nome e texto; roda do mouse, direcional e teclado até as duas pontas, em foto; texto sem nome sem teste | média |
| D8 | não, a letra maior não refaz linhas nem páginas | tamanho de 80% a 110% no menu do mod; velocidade do texto é "Messages" em Other > System do próprio jogo, em foto 2026-12-23; mudar o valor não medido. Hoje a quebra vem pronta de `tools/ed3/insert.py`, em colunas de 8 pontos; em 110% a DLL estreita a letra para caber (1917 de 28168 linhas de fala, até 85% da largura), sem sair da caixa pelo cálculo. Caminho medido em 2026-12-23: quebrar nas ferramentas já pela largura da letra em 110%; 207 páginas pediriam uma página a mais | alta |
| D9 | sim | seção 2.7 | alta |
| D10 | sim | seção 2.10; Original, Recommended e Maximum em foto; de fábrica Maximum, decisão dela, 2026-12-23 | baixa |
| D11 | não provado, falta ela ouvir | seção 2.16 | média |
| D12 | sim | seção 2.8 | média |
| E1 | sim | seção 2.17 | média |
| E2 | não provado | só há Windows 11 e uma placa neste PC | - |
| E3 | não provado | acento e pasta sem escrita vistos (seção 2.17); outros idiomas do Windows sem teste | média |
| E4 | sim | autoteste: 40 processos mortos durante a gravação, sempre um arquivo inteiro; no jogo, 3 mortes com F5 repetido, save íntegro; saves reais dela não usados | média |
| E5 | sim | X da janela, "Quit" do título e Alt+F4 encerram com código 0 | baixa |
| E6 | não provado, falta ver a caixa | registro visto em 4 falhas provocadas no jogo escondido: queda (seção 2.17), exe com um byte trocado, Direct3D que não abre e pasta sem escrita (registro em `%LOCALAPPDATA%\The Legend of Heroes III`); cada uma tem uma caixa em inglês, que no teste escondido só vai para o registro | baixa |
| E7 | não provado | não testado pela Steam | baixa |
| F1 | não | título, fala, menus, loja, livro, mapa, gravar, carregar, batalha até o fim, lista de magia e subida de nível vistos por roteiro; faltam os vídeos e um roteiro único do começo ao fim | média |
| F2 | sim | seção 2.15: áreas, batalhas comuns e todos os chefes da história, por saves montados; vitória dos chefes provocada pela memória | média |
| F3 | não | final e créditos abertos, com a narração ainda em japonês; vídeos não abertos; legendas são da tradução | alta |
| G1 | não provado | instalador é de outra etapa (`tools/install.py`, de outro agente) | média |
| G2 | sim | exe com um byte trocado: nada muda e nada é gravado (seção 2.17) | baixa |
| G3 | não | manual não escrito | baixa |
