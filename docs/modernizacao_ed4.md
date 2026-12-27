# Modernização: ed4 (IV, A Tear of Vermilion)
Estado (2026-12-23): fase 1 feita; da fase 2, feitos: camadas e filtros por camada (A6, A12), texto em HD com rótulos e títulos (A7), histórico de falas (D7), salvamento rápido (D3) e automático (D9), acelerar 2x/3x (D4), foto (D12), tema do menu (D5), vídeos (F3), som (D11, seção 2.12), perfis (D10), Smooth motion (B5, falta ela ver), pasta com acento (E3) e o percurso em inglês por roteiro (seção 2.11). A DLL abre o jogo sem o DVD na unidade, escondido e mudo. O exe não muda no disco.
Decisão dela, 2026-12-23: de fábrica, a letra original do jogo e o perfil Maximum; a letra em HD fica como opção desligada, em Sitka Text. Logotipo A, Palatino; título sem o eco.
Próximo passo: achar a parada rara ao abrir a loja (seção 2.2); ela aprovar o tema; depois o 4º item da seção 3 e o controle real. Ao juntar o commit df763da do ed5 (letra coberta por janela), refazer as fotos da seção 2.11. B1 a B4, B6 e janela visível: só com OK dela.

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
- Trava de velocidade: `Flip` espera por timeGetTime; `FrameRate` do registro em 1/256 de 1/60 s. O ritmo hoje é da DLL (seção 2.13).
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
- Com os filtros desligados, a conta dos donos, a cópia do mapa sem personagens e a anotação das peças não rodam (`wanted`: um filtro perguntou há menos de 1 s). Fica uma cópia da área do mapa por quadro, que o F8 usa. Custo em tempo de quadro: não medido.
- Visto em 2026-12-23, a 1280x960: F8 com os filtros desligados; filtros ligados pelo menu com o jogo aberto e valendo ao fechar o menu, andando e no menu do jogo, com os personagens sem filtro; F8 de novo depois de desligar.
- Imagem de fábrica: com os filtros desligados, 0 pontos diferentes da DLL anterior fora do que o próprio jogo animou entre as duas fotos; loja, fala, menus e rua em 1920x1080 e 2560x1440; em 3840x2160 a comparação da mesma cena vale só para a rua e o menu dela (a loja saiu fora de passo entre as duas DLLs). Batalha não comparada com a DLL anterior.
- Quedas 0xC0000005 de 2026-12-22 e 2026-12-23: a do mapa 5 com causa provada, uma com causa provável, uma sem registro. Ver a seção 2.5.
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
- Nome de lugar na lista de saves: até 14 letras; os de 15 saem mais curtos só ali ("Rich Man's Rd.", "Old Torcas Rd.", "Twin Towns Rd.", "Nephthys Shr.", "Durga's Sanct."), porque o jogo só tem 14 letras antes da data (`draw_save` em `text.cpp`). O save e as falas mantêm o nome inteiro.
- `hd_text=0`: quadro do jogo igual ponto a ponto à DLL anterior fora do que o jogo anima (pessoas, água, contorno que pisca, título aceso); casa, rua, loja, fala, menus, saves, campo e batalha em 1920x1080.
- Loja e comparação de equipamento: a DLL põe o contorno da quantidade no número e afasta os números de "Magic", "Resist" e "Speed" (commit 7c40327). Vale também com `hd_text=0`.
- Troca de tela e abertura do menu (mistura de 0,2 s): a letra já aparece em HD e acompanha a mistura (commit cc8b06a). Visto em foto a cada passo. Escurecimento da tela inteira: não fotografado.
- Não vistos: ver o fim da seção 2.11.
- Custo por quadro: não medido.

### Rótulos, números e títulos (`runtime/ed4/src/labels.cpp`)
- Em HD: "Lv.", HP, MP, AT e seus números, "ROZE", "PISCA" e os títulos dos menus, com o degradê e a sombra das letras do jogo.
- "ROSE" virou "ROZE", a grafia da tradução. O disco do painel é imagem e também diz ROZE nos dados de hoje: visto com a letra original.
- Perguntas de sim ou não do programa (0x491570, 8 chamadas, um só cálculo em 0x4911E0): com a tradução, a caixa das respostas tem uma letra a mais (byte 0x49127A). "Yes" mede 27 pontos em Sitka e 29 em Verdana; cabiam 24.
- Resolvido na base em 2026-12-23: com o cursor em "Yes", pontos escuros acima do "Y" (e nas linhas da loja). Procurar primeiro na mesma linha foi testado e recusado: tirava metade deles e criava um dente dourado na moldura ao lado de "Battle".
- Aberto: em 2026-12-23 o jogo parou uma vez ao abrir a conversa da loja, em 1920x1080 de fábrica, com os três jogos abertos juntos. Não se repetiu em 17 inícios novos nem em cerca de 70 aberturas seguidas. Causa desconhecida. O registro olhava a linha da janela; agora olha a que desenha, e a próxima parada diz onde foi ("No picture for 10 s").
- "----" sai com traços separados em Palatino Linotype.
- Título aceso do menu: branco, como no original; a luz ao lado da palavra acompanha.
- Visto em 1920x1080: painel, menu, Save/Load, loja, título do jogo e trocas de tela.

## 2.3 Histórico de falas
- Página "Dialogue" do menu do mod, da base. Nome e texto entram quando a fala começa (0x479D80) e a cada letra (0x479F24).
- Fora do histórico: descrição de lugar do mapa-múndi (chamada 0x490F20), avisos e a janela 0x459A30. Os livros da biblioteca (mapa 5) são fala comum e entram.

## 2.4 Salvamento rápido (`runtime/ed4/src/quick.cpp`)
- F5 grava, F9 carrega; trocam-se na página "Controls". O jogo usa F1, F2, F3 e F10 (tabela de teclas em 0x1D228C0).
- Arquivo: `SaveData\QUICK.DAT`, ao lado dos saves; o jogo nunca abre esse nome. Conteúdo: 12 bytes (marca, tamanho, soma) e o save que o próprio jogo escreve.
- Gravar: o jogo grava em `QSV.TMP` (0x4930A0, pelo comando 0x469E20 do roteiro, que segura o erro); a DLL confere, junta a soma e troca o arquivo de uma vez.
- O jogo não olha o erro do último pedaço, gravado no fechamento (0x40FE46): a DLL olha (sinal de erro do arquivo e resposta do fechamento) e desiste se falhou. Desiste também com menos de 1 MB livre na pasta dos saves.
- Carregar: soma conferida, e a mesma sequência do "Load" do menu (0x430E07).
- Antes de esvaziar o mundo, a DLL abre `QSV.TMP` (até 5 tentativas de 50 ms) e o mantém aberto até o jogo ler: `kLoad` fecha o jogo se não o abrir. Se não der, "The save could not be read" e o mundo fica como estava.
- "No quick save yet" só quando o arquivo não existe; existe e não abre: "The quick save could not be read".
- Selar e conferir o selo: `runtime/ed4/src/seal.h`, com autoteste (`check_seal`: inteiro, 1 byte a menos, 1 byte trocado, zeros no fim).
- Momento seguro: a pergunta de 0x46DC8E, a mesma que aceita F1. O jogo só chega ali com o personagem solto no campo. A gravação acontece em 0x4A08E2, na linha do jogo.
- Fora dali: "You cannot save right now" ou "You cannot load right now", e nada muda.
- Visto: gravar, andar, carregar, gravar de novo; recusa em fala, loja, menu, batalha e título; sem arquivo; 1 byte trocado; arquivo travado; pasta que não deixa gravar. O arquivo anterior ficou intacto nas falhas.
- Visto em 2026-12-23, com falha provocada numa DLL de teste: último pedaço cortado no F5 e no automático, e disco dado como cheio: aviso, `QUICK.DAT` anterior intacto e carregado depois. `QUICK.DAT` e `QSV.TMP` presos por outro programa: aviso, e a pessoa segue andando. Disco cheio de verdade: não testado.
- Não visto: recusa no meio de uma cena da história e no mapa-múndi.

## 2.5 Linhas de execução e o teste da queda
- A janela e o desenho do jogo são linhas de execução separadas (0x4A2351 cria a do jogo). A DLL só chama funções do jogo pela linha dele.
- Teste de 2026-12-23, filtros FSR 1 no cenário e na interface e texto em HD: a loja aberta e fechada 40 vezes por rodada, com foto na abertura, ao fechar e na abertura seguinte (120 fotos).
- Resultado: 2 rodadas, 80 aberturas e 240 fotos, nenhuma queda e nenhuma foto com filtro saindo sem filtro.
- Registro de queda: a linha "UNHANDLED EXCEPTION" traz endereço e módulo, e a linha "Map N, entry N" diz a cena. Ao abrir de novo, o registro que tem uma queda é juntado a `gagharv_crash.log`, ao lado do ini.
- Provado com queda provocada na cópia de teste (lista de pessoas apontada para o nada, mapa 214): endereço 0x42D6C3, `ED4_XP.EXE`, mapa 214, guardado na abertura seguinte.
- Queda de 2026-12-23 (mapa 5, entrada 4): o mapa 5 só tem a entrada 0. Causa: o teste pediu uma entrada que não existe (4 é a passagem, o 3º número de `mapa:`).
- O jogo não confere a entrada (0x467427): lê outro trecho do roteiro como lista de figuras e descomprime uma figura por cima do heap do Windows. A queda vem depois, em qualquer lugar.
- O original sem o mod e em japonês faz a mesma escrita, nos mesmos endereços do jogo (visto com a guarda).
- Quantas entradas um mapa tem: (u16 em 0x2C do roteiro - 0x1C) / 26. Vale nos 376 mapas das duas versões.
- As 1300 trocas de mapa da história usam entradas que existem: jogando, não acontece.
- Proteção: `load_map` de `quick.cpp` (0x42D478, por onde passam a troca de mapa, o jogo novo e o save) usa a entrada 0 e escreve "Map N has no entry N" no registro. Conta em `entries.h`, teste em `entries_test.h`.
- Queda de 2026-12-22, 13:35 (causa provável, não refeita): save do original aberto na tradução daquele dia, que mudava comandos de lugar; o jogo executou o comando 0xC1, que não existe. Hoje nenhum dos 92450 comandos conferidos muda de lugar (`insert.py` garante).
- Queda de 2026-12-22 na loja com foto: sem registro e sem prova. Era uma DLL de desenvolvimento, com a foto fora da linha do desenho; isso mudou no commit 0be555e.
- Guarda de memória (2026-12-23, DLL só de teste, fora do git): cada bloco pedido ao Windows pelo jogo, pelas DLLs dele e pela nossa fica em páginas próprias; escrever fora, ou depois de liberado, para na hora com endereço e pilha.
- Rodado com o mod em inglês, 18 rodadas, guarda no fim e no começo do bloco: 291 mapas (142 com a guarda no fim, 176 no começo), 253 salvamentos automáticos, F5/F9, loja com foto, compra, falas, menus, luta. Única escrita errada: a do mapa 5, entrada 4. Com a proteção, a mesma troca não escreve nada fora.
- Rodado no original sem o mod e em japonês: loja com foto, falas, menus, luta e 13 trocas de mapa. Também só a do mapa 5, entrada 4.
- Com a guarda no começo aparece sempre uma escrita em ntdll+0x930DB, dentro de HeapCreate: é o Windows marcando o próprio cabeçalho, efeito da guarda.
- A guarda não vê: a memória própria do jogo (24 MB em 0x4E2848), pilha e variáveis fixas, o espaço antes das superfícies de imagem, escrita feita pelo núcleo do Windows.
- Não rodado com a guarda: modo janela (o jogo recusa sem tela de 16 bits), 85 mapas, nome maior que os da tradução, capítulos jogados em sequência.

## 2.6 Vídeos (`runtime/ed4/src/movie.cpp`)
- São três, em `LIB`: `LOGO.avi` ao abrir; `ED4OP1.avi` e `ED4OP2.avi` em "New Game", um depois do outro.
- O filme é sempre o original: primeiro o de `LIB\` na pasta do jogo, depois o de `ED4_XP\LIB\` do disco.
- O inglês é `LIB\ED4OP1.ovl` na pasta do jogo, também quando o filme vem do disco. A DLL o desenha em cada imagem, antes de mostrar.
- Dentro do `.ovl`, por texto: quadro inicial e final, retângulo, furo (onde há letra japonesa), cobertura e tinta do inglês. Formato em `runtime/ed4/src/movie_words.h`.
- O texto japonês não se mexe: um furo por texto basta, e a DLL o enche com a cor dos pontos em volta em cada imagem. Quadro pulado não atrapalha.
- O inglês surge e some junto com o original, no vídeo refeito e no `.ovl`: tabela `QUANDO` de `tools/desenha_filme.py`, em quadros (surge, nítido, some).
- Conferidos ao ler: tamanho até 16 MB, tamanho do filme, retângulos, tempos e fim exato. Arquivo ruim: filme sem o inglês e linha "Video words ...: broken" no registro.
- Gerador: `tools/legenda_filme.py`. Fonte e versão do logotipo saem de `traducao/escolha.json`, que `tools/imagens_finais.py` grava; sem o arquivo, Palatino e nenhum logotipo. Ela escolheu o A, Palatino, em 2026-12-23.
- Fonte larga: a letra diminui de 17 para baixo até as linhas caberem.
- ED4OP2 (logotipo): `LIB\ED4OP2.ovl`, no pacote só quando há logotipo escolhido. O fundo sob as letras japonesas vai pronto no arquivo, um por quadro, em ponto menor (campo `step`): a cada 8 pontos no trecho parado, a cada 3 quando o anel e os pássaros passam.
- Fundo do ED4OP2, por trecho: 558 a 628, branco em volta; 628 a 654, cada círculo do anel completado com o resto dele mesmo; 654 a 684, a letra descontada da imagem, o que devolve o pássaro que passa por cima.
- O anel empurra as letras até o quadro 662: o gerador mede o empurrão em cada círculo e desconta a letra no lugar certo.
- O subtítulo "THE LEGEND OF HEROES IV" é o do filme, e entorta com o anel como no original.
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
- Com o `.ovl`, no jogo a 544x408 (um ponto do filme por ponto da tela): OP1 inteiro com 5099 imagens, 0 perdidas, 169,93 s em 169,96 s, atraso médio de 0,5 ms e máximo de 27,1 ms.
- Foto dos dez textos contra o mesmo quadro do vídeo refeito, já com a suavização do desenho na tela: diferença média na área do texto de 3,2 a 4,9 em 255 sobre pintura e 0,9 no fundo preto. O próprio vídeo refeito, fotografado no jogo, dá de 0,8 a 4,2 contra si mesmo.
- A maior diferença é no texto 6 (4,9): o enchimento do fundo sob as letras é outro. A olho, sem japonês à vista nos dez.
- ED4OP2 com A e com B, comparado com o filme original na passagem do anel e dos pássaros (628 a 674, desenhado fora do jogo): sem mancha nem resto do logotipo japonês. No meio do pássaro, a forma dele fica borrada onde havia letra. No jogo, a 544x408: as duas vistas em foto; atraso médio de 0,8 e 1,4 ms, máximo de 32,8 ms, 17 e 19 imagens perdidas, com o escurecimento de pular dentro da conta.
- Sem o `.ovl`, ou com ele cortado: o filme toca em japonês e o jogo segue. Com o filme só no disco e o `.ovl` na pasta: inglês. Os três vistos em 1920x1080.
- Medido em 1920x1080, vídeos inteiros, antes do `.ovl`: LOGO 5,27 s em 5,31 s; OP1 170,00 s em 170,04 s; OP2 123,27 s em 123,30 s. Atraso médio de 1,0 a 2,3 ms, máximo de 33,3 ms. São 30 imagens por segundo.
- Esse atraso não inclui o da placa de som nem o do desenho na tela.
- Visto em foto: 1920x1080, 2560x1440, 3840x2160 e 1024x768 (simuladas); inglês nos textos do OP1; menu do mod aberto, perda de foco e F11 no meio; X da janela no meio (saiu com código 0).
- Pular visto com Enter, Espaço, Esc, clique e controle simulado (A no LOGO e no OP1, B no OP2).
- Imagens perdidas: 0 a 5 por vídeo fora do escurecimento, estimado de uma rodada sem fotos no meio; cerca de 17 no escurecimento, em que o jogo só dá 32 passos. Atraso máximo nessa rodada: 60,4 ms.
- Autoteste: `check_movie_words` em `runtime/common/tests/self_test.cpp` (furo, tempos, surgir e sumir, arquivo cortado em cada tamanho, campos errados).
- Não visto: som ouvido por alguém, janela visível, controle real, filtros e TV antiga por cima do vídeo, volume mudado no jogo.
- Acelerar não muda o vídeo: Tab segurado por 20 s e 30 s no OP1, 170,00 s de vídeo em 170,03 s. Durante um vídeo `may_hurry` responde não.
- F12 fotografa o quadro do vídeo. F8 recusa com "No photo without the interface right now": ali não há mapa. O menu abre por cima e o vídeo segue.
- III e V: os vídeos do V (`.mmv`) são desenhados pelo próprio jogo e aparecem com o mod (visto o começo da abertura); o III não tem arquivo de vídeo. Nada a consertar neles.

## 2.7 Acelerar (D4, `may_hurry` em `runtime/ed4/src/quick.cpp`)
- Tab ou RB: segura ou liga/desliga, 2x ou 3x (`[game] fast_speed`, `fast_key`; página "Game"). De fábrica: segurar, 2x.
- O relógio que o jogo lê (`timeGetTime`) anda mais depressa e nunca volta. Nenhum quadro de lógica é pulado.
- Vale: batalha e fala (decisão dela, D4: sem mexer em história, vídeo e música). Não vale: cena sem fala, andar, menu, título, listas e escolhas ([0x4E26A0]+0x18 maior que 0).
- Batalha: [0x4E1218] diferente de 0 (posto em 0x4011ED, zerado em 0x401CC4 e 0x402297).
- Fala: caixa em [mundo+0x3CA0], com +4 igual a 1 (aberta; 2 é a do mapa-múndi) e +0x178 diferente de 0 (há texto nela).
- Medido pelo relógio do jogo em 2026-12-23, 3x ligado: narração e fala da abertura de New Game 3x, os trechos da mesma cena sem fala 1x; batalha do mapa 93 3x (a lógica também: seção 2.13); lista de comandos da batalha, andar, menu e título 1x.
- Quem olha a memória é a linha do jogo, a cada quadro (`note_hurry`), e a resposta fica guardada: em janela, a linha da janela também pede a hora quando redesenha a imagem (WM_PAINT, 0x4A2863).
- Fim de música: nenhum comando do jogo espera uma música acabar (as funções da DLL de som em 0x1D230A0 a 0x1D230B8 só tocam, param e mudam o volume; o comando 2A mede tempo pelo relógio). Por isso não há aqui o `performing()` do V.
- Música: DXWDEV e MIDIDEV não importam `timeGetTime`.
- Música medida em 2026-12-24, numa batalha, com 3x: com o botão, relógio do jogo 3,00x e música 0,9999x (80 s); sem ele, 1,0000x (86 s). Medida: o trecho que toca no DirectSound, achado no WAV, contra o relógio real. Música em MIDI (opção do jogo) não medida; ninguém ouviu. Medidor: `work/guardado/musica`.

## 2.8 Salvamento automático (D9)
- Ao trocar de mapa (0x42D9F8), assim que a pessoa pode andar. O save é o que o próprio jogo escreve, como no F5.
- Arquivos: `SaveData\GAGAUTO1.DAT` a `GAGAUTO5.DAT`, em rodízio, da base. O jogo abre saves pelo número e não lista a pasta (lido no executável).
- O save do jogo tem tamanho variável (8 a 20 KB); a DLL completa com zeros até 128 KB, porque a base pede tamanho fixo.
- Se não gravar: aviso "Automatic save failed", também no registro. Desligado no menu: nada é gravado e não há aviso (`autosave_on()`).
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
- Feito por roteiro, em cópias de teste apagadas em 2026-12-23 (roteiros e saves em `work/guardado/runtime/ed4_texto`): o jogo é levado ao mapa pedido, a conversa é aberta e cada passo vira foto. Não é uma partida jogada do começo ao fim.
- Mapas: cerca de 60, do prólogo ao fim (números 2 a 380). Nenhuma letra cortada, fora da caixa ou original onde devia ser HD.
- Lojas: mapas 2, 40, 46 e 125. Hospedagens: 7 e 55. Guilda: 3. Livro: "Saphy the Swordswoman, Volume 1", na biblioteca do mapa 5, só o começo. Mapa-múndi: aberto pelo item, visto inteiro.
- Batalhas: Sheep Road até a vitória e "Level Up!"; caverna do mapa 203 com 6 técnicas; chefe Belias (368); mapa 336. Derrota: "You lost the battle" e volta ao último save.
- Título de parte e narração: mapas 50, 266, 268 e 270. Encerramento: mapa 61, créditos e cronologia até o fim, epílogo no navio (307, entrada 2, com o sinal que o comando 87 liga).
- Letra em HD solta depois que a fala fecha: busca refeita em 1565 pares de foto e quadro do jogo, todos os casos vistos em folha (204 no painel, 134 no resto); nenhuma. Tudo era fala normal ou aviso do mod.
- Nome amarelo sobre "Avin" no painel (mapas 68, 93, 274 e outros): só aparece quando o teste salta para o mapa. A cena escreve o nome contando com a janela de fala já aberta do mapa anterior. Igual com `hd_text=0` e com a DLL antiga; trocando de mapa com a fala aberta, sai limpo.
- Item cinza-escuro no menu ("Rhea Elixir", "Unequip"): cor do jogo para "não pode ser usado agora", constante em 8 fotos seguidas, igual com HD ligado, desligado e no quadro do jogo.
- Mapa-múndi: descrição vista em Anor Road, Cathedral, Aiton Cave, Torcas Cave e Echo Woods. O mouse não rolava o mapa e o ponto fugia para a borda: o jogo devolve o ponteiro ao centro e a base contava isso como movimento (consertado em `common/host.cpp`, commit 2c6aef6).
- Livros: os 16 da biblioteca abertos e lidos página a página (cerca de 170 fotos). Letra certa em todas; em 5 livros algumas páginas foram fotografadas no meio da escrita.
- Chefe final: é o Belias transformado do mapa 368 (roteiro 0x2CAD); depois dele o jogo vai ao mapa 378 e ao encerramento.
- Batalhas disparadas pelo próprio mapa, até golpes e técnicas: 247 (eventos 2 e 3), 214 (evento 1) e 45 (evento 5).
- 93, 274 e 113: a luta só abriu chamando a linha do roteiro. A cena que leva a ela espera pessoas que a história anterior põe no mapa. Em 93 a luta parou na primeira ordem ("Cannot use magic"), em 274 o grupo não entra em campo e em 113 o jogo recua ("Cannot form up. Retreating."). Precisa de partida jogada.
- Saves montados: meio (mapa 214, parte 2, nível 24) e fim (mapa 360, parte 4, nível 45, sinais 1 a 640 ligados) gravados e carregados pelo menu do jogo, e com F5 e F9. Não são saves de partida jogada.
- Nome de lugar com 15 letras empurrava a data uma casa na lista de saves e deixava um número sobrando ao gravar por cima. Resolvido (commit 93ae6ad): os cinco nomes vistos com texto em HD e do jogo, gravando outro nome por cima e voltando.
- Mapa-múndi, arte do original contra a tradução: "Balloa" e "Brizahc" no desenho, "Baloa" e "Brizack" no texto.
- Japonês que sobrou, todo em imagem e já em `traducao/ed4/imagens.tsv`: comandos do anel de batalha (LIB/BATTLE.DAT 778), títulos de parte (LIB/CHR.DAT 809 e 544, CHR.DAT 808), créditos e cronologia (EFFECT.DAT 44).
- Loja: o lugar do aviso "Not enough roze." fica mais escuro depois que ele fecha. É do jogo: igual com a DLL antiga e `hd_text=0`.
- Queda causada pelo teste, não pelo mod: a barra de vida tem largura vida x 47 / máximo, sem limite (0x479770). Vida posta à mão acima do máximo derruba o jogo quando o nível sobe e o máximo é recalculado (0x45ED50). Com vida normal, a mesma luta termina bem.
- Queda causada pelo teste: batalha chamada por fora do roteiro repete o comando 20 dentro da própria batalha até acabar a memória. Zerar a linha do roteiro ao carregar resolve.
- Não vistos: a história jogada em ordem e batalha em todas as regiões.
- Lutas de 93, 274 e 113, uma tentativa a mais de cada pelo roteiro, sem conseguir jogar: 93 (0x1777) abre, mas os botões do teste caíram em "Retreat"; 274 (0x2735) abre com os inimigos no painel e ninguém no campo; 113 (0x0E5B) dá "Cannot form up. Retreating.". Parado a pedido do coordenador.

## 2.12 Som, pasta com acento e controle
- Volumes de música e de efeitos e silêncio atrás de outras janelas: página "Sound", da base. Regra do IV em `.music` (`runtime/ed4/src/game.cpp`).
- Som do jogo: música com 524288 bytes e marcas 0x180; efeitos com 65536 bytes; vídeo com marcas 0x980E0 (conta como música).
- Medido pelo volume pedido ao DirectSound, sem ouvir: 95% dá -45, 90% dá -92; sem foco, -10000 nos dois; com foco, volta ao anterior; "Still heard" mantém.
- Música em MIDI: só por opção do jogo ("BGM Device"; de fábrica é Wave). Toca por MCI (`mciseq.dll`), e o volume do jogo não vale nela (SetVolume de `MIDIDEV.DLL` é vazio).
- O volume da página "Sound" vale nela: `scale_midi` (`runtime/common/sound.cpp`) muda o controle 7 de cada canal nos blocos que o `mciseq.dll` envia. As 66 músicas do IV e as 66 do III definem esse controle antes da primeira nota.
- Não usar `midiOutSetVolume`: falha, ou abaixa o jogo inteiro no misturador do Windows, que guarda o valor.
- Medido com a sessão no mudo, pico na tela de título: 97% 0,15 a 0,36; 25% 0,07 a 0,08; 1% 0,003; sem foco 0; com foco volta. O volume da sessão no Windows ficou em 1,00.
- `gagharv_runtime.log` em UTF-8 também nos caminhos: visto em `José\` ("Not found", "Video").
- Pasta com acento: o jogo não abria em `Coleção\` (a base comparava o caminho do Windows com UTF-8, commit 0a6ee2c) nem em `José\` (0x4A6BE9 lia o é e a barra como uma letra japonesa, commit 0f1b3a2).
- Visto nas duas pastas, com `DISC\` dentro: vídeo, carga, F5, F9, troca de mapa, foto e menu. Não depende de nome curto 8.3. Os saves ficam na pasta do jogo.
- Sem a DLL o jogo para antes, no aviso do disco, com ou sem acento; não dá para comparar.
- Não testado: pasta com letra fora da página de código do Windows (japonês, "Łódź").
- Controle simulado: título, fala, menus, loja com compra, batalha, andar e menu do mod. RB segurado: 2,0x na fala e na batalha, pelo relógio do jogo; no menu do jogo continua 1,0x. O aviso "2x" aparece na fala e não aparece no menu nem parado no mapa (commit a10815d).
- O botão usado no menu do mod chegava ao jogo ao fechar (B abria o menu do jogo). Consertado na base (commit 25dd1af), com caso no autoteste; visto fechando com B segurado, Back+Start e direcional segurado.
- Mouse no menu do mod: setas, barra, abas e X; a roda rola a página "Dialogue", a única que rola.
- Alt+F4: no campo, na fala, no menu do jogo, no menu do mod, no escurecimento e de 0 a 100 ms depois do F5: sempre código 0, `QUICK.DAT` inteiro, nenhum resto.

## 2.13 Smooth motion e ritmo (B5, `runtime/ed4/src/motion.cpp`)
- O jogo põe mapa e pessoas pelo relógio dele (0x42DF10: posição entre duas casas, em pontos). A opção "Frame Rate" (x1, x2, x4, Fix) diz quantas imagens faz em cada 1/60 s: [0x1D22C24] agora, [0x1D22C28] a escolhida; [0x1D22C08] e [0x1D22C09] dizem se espera a tela.
- De fábrica ("Fix"): 60 imagens por segundo, 4 pontos por imagem, casa de 16 pontos em 67 ms.
- "Smooth motion", na página "Game": sempre x4, 240 imagens por segundo, 1 ponto por imagem, a mesma casa em 67 ms. Desligar devolve a opção da pessoa. É do próprio jogo: nada é inventado nem misturado.
- Desligada em Original, ligada em Recommended e Maximum. De fábrica: ligada.
- O ritmo é da DLL em todos os casos: funções `Flip` (0x1D24E44) e "dá tempo?" (0x1D24E48) da tabela. Cada imagem tem a sua hora, contada da anterior. Atrasou uma inteira: a seguinte não é desenhada, e o jogo passa por ela (já era assim).
- Se não der tempo cerca de 25 vezes seguidas (PC lento, ou o jogo acelerado; um tranco só, de até 100 ms, não basta), Smooth motion cai para 60 imagens por segundo e só tenta as 240 de novo 10 s depois, pelo relógio do jogo (3,3 s com 3x). Imagem que o jogo pede "sem espera" (tempo 0: 0x432A7A e 0x432AC1, uma cena de 4 s) não conta como atraso.
- A conta do ritmo está em `runtime/ed4/src/pace.h`, com autoteste (`check_pace`).
- Defeito consertado: em tela cheia, x1, x2 e x4 esperavam a varredura do monitor, que a DLL responde na hora; a casa saía em 6 a 29 ms em vez de 67. Só acontecia com quem trocasse a opção.
- Defeito consertado: com "3x", o relógio corria 3x, mas a lógica ia a 2,4x na fala e 1,2x a 1,8x na batalha, porque a espera do jogo não encurtava. Agora 3,0x na fala e 2,8x a 3,0x na batalha, com e sem Smooth motion ([mundo+0x34], contador da lógica).
- Medido em 2026-12-23 no campo, pela memória do jogo, a 1280x960, com outras tarefas no PC. Tempo entre duas posições:
- Ligado: 4,2 ms em média (90% entre 2,1 e 6,4), 1 ponto em 98% das mudanças no caminho reto.
- Desligado: 16,7 ms (14,9 a 18,3); antes deste ritmo, 17,5 ms (15,0 a 20,5).
- x1, x2 e x4 escolhidos: 16,7, 8,3 e 4,2 ms.
- Visto: ligar e desligar no menu com o jogo aberto; fala, batalha, menu, cenas 313 a 320 seguidas; LOGO no tempo certo.
- O comando 8E do roteiro (só na cena 313) pede "Fix" dali em diante; com Smooth motion ligado ele não vale. Nenhum defeito visto, mas o trecho exato não foi fotografado.
- Não medido: janela visível, tela de 120 Hz ou mais, desempenho.

## 3. Plano da fase 2
- 1º: separar mapa, sprites e interface (A12): feito em 2026-12-22.
- 2º: salvamento rápido (D3) e automático (D9): feitos em 2026-12-23.
- 3º: texto em HD e histórico (A7, D7, D8): feitos em 2026-12-23; de fábrica a letra é a original, decisão dela.
- 4º: mais cenário nas laterais (A4): o item mais difícil deste jogo. Smooth motion (B5): feito em 2026-12-23.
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
| A6 | sim | fotos com e sem filtro em 1920x1080, 2560x1440 e 3840x2160 (simuladas): só cenário e interface mudam, 0 pontos de sprite alterados; FSR 1 de fábrica nos dois | alta |
| A7 | sim, como opção: ela escolheu a letra original de fábrica, 2026-12-23 | letra na resolução da tela em fala, loja, menus, equipamento, itens, saves, batalha, painel, rótulos, títulos de menu, narração do início, epílogo e subida de nível, em 1920x1080; loja e menus também em 1280x720 e 3840x2160 (simuladas); três fontes em `docs/fotos_fonte/ed4/`; limites na seção 2.2 | média |
| A8 | não provado | a imagem inteira cresce com a tela, então a interface não encolhe; conferir quando houver tela larga | baixa |
| A10 | sim | neutra: 0 pontos diferentes em 1920x1080 (em 3840x2160 só a gente animada); brilho e gama mudam a imagem, em foto | baixa |
| A11 | sim | CRT Lottes com o mesmo aspecto em 1920x1080, 2560x1440 e 3840x2160 (simuladas), em foto | baixa |
| A12 | sim | loja, fala, menu, formação, equipamento, itens, magias, rua, campo, batalha e início da história com 0 pontos de sprite alterados; cada filtro visto em pelo menos um tamanho; não vistos: mapa-múndi (pede um item), efeito de magia e as duas cenas com a área deslocada | alta |
| A13 | não provado, falta monitor HDR | "HDR output" e "White of the game in HDR" (80 a 480 nits, de fábrica 200), na página "Colors"; desligada de fábrica e só oferecida com o HDR do Windows ligado no monitor da janela. Autoteste: preto, branco, cinza e milhares de pontos com a luz certa (erro abaixo de 0,5%); sem HDR ou desligada, nenhum ponto muda; a foto é sempre a mesma. Da base, vista só no ed3. A imagem em HDR não foi vista | média |
| A14 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A15 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A16 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A17 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A18 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A19 | falta ela testar | mapa, em foto; batalha não vista; `docs/PLANO.md`, "Moldura nas laterais" | média |
| A20 | não | zoom do mapa não feito | média |
| A21 | não | depende de amostra aprovada por ela | média |
| A22 | não provado | predefinições do CRT prontas na base; sem foto neste jogo | baixa |
| B1 | não provado, aguarda OK dela | - | média |
| B2 | não provado, aguarda OK dela | - | média |
| B3 | não provado, aguarda OK dela | - | baixa |
| B4 | não provado, aguarda OK dela | - | baixa |
| B5 | não provado, aguarda ela | 1 ponto por imagem, 240 por segundo, na mesma velocidade de andar (seção 2.13); janela visível não medida | alta |
| B6 | não provado, aguarda OK dela | - | média |
| C1 | não provado | Xbox por XInput e controles da Sony por mensagens da janela, da base; só controle simulado (seção 2.12); falta o real | baixa |
| C2 | não provado | título, fala, menus, loja, batalha e menu do mod percorridos com controle simulado (seção 2.12); falta o real | média |
| C3 | não provado | da base; sem teste neste jogo | baixa |
| C4 | não provado | menu de remapear da base ligado às teclas deste jogo; sem teste | baixa |
| C5 | não | o jogo não mostra botões do controle | média |
| C6 | não provado | zona morta e velocidade do ponteiro no menu; o jogo não usa vibração | baixa |
| C7 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| D1 | sim | menu em inglês, páginas em foto; teclado, controle simulado, mouse e roda (seção 2.12) | baixa |
| D2 | sim | ajustes guardados pelo menu; arquivo com lixo e arquivo cortado no meio abrem com os valores de fábrica no que falta | baixa |
| D3 | sim | F5 e F9, arquivo separado, só no campo; falha e arquivo estragado vistos (seção 2.4); o automático ao trocar de área é o D9 | alta |
| D4 | sim | seção 2.7; velocidade medida pelo relógio do jogo; música medida: não acelera; não ouvida | média |
| D5 | sim | seção 2.10; as 8 páginas em foto em 1920x1080, 640x480, 3840x2160 e 2560x1080 (simuladas); aprovação dela pendente | média |
| D6 | não provado | Home (menu; F1 não abre, é do jogo), F5, F9, F8, F12 e Tab; o jogo usa F1, F2, F3 e F10 (tabela 0x1D228C0) e a DLL não toca nelas; troca de teclas sem teste | baixa |
| D7 | não provado | página "Dialogue" (seção 2.3); roda do mouse vista com um livro inteiro; falta o controle real | média |
| D8 | não, a letra maior não refaz linhas nem páginas | tamanho de 80% a 110% no menu, visto nos dois extremos em loja e menus, sem refazer linhas nem páginas; a velocidade do texto já existe no jogo. Hoje a quebra vem pronta de `tools/ed4/insert.py`, em colunas de 8 pontos; em 110% a DLL estreita a letra para caber (4131 de 35673 linhas de fala, até 83% da largura), sem sair da caixa pelo cálculo. Caminho medido em 2026-12-23: quebrar nas ferramentas já pela largura da letra em 110%; 10 páginas pediriam uma página a mais | alta |
| D9 | sim | seção 2.8; lista, carga e rodízio dos 5 arquivos vistos | alta |
| D10 | sim | Original, Recommended e Maximum, da base (`docs/modernizacao_ed3.md`, seção 2.10), em foto; passa a "Your own" ao mudar um filtro; de fábrica Maximum, decisão dela, 2026-12-23 | baixa |
| D11 | sim | seção 2.12; medido pelo volume pedido, não ouvido; também na música MIDI | média |
| D12 | sim | seção 2.9 | média |
| E1 | não provado | a base recria o vídeo quando o dispositivo se perde; sem teste neste jogo | média |
| E2 | não provado | só há Windows 11 e uma placa neste PC | - |
| E3 | sim | `Coleção\` e `José\` com `DISC\` dentro (seção 2.12); letra fora da página de código do Windows não testada | média |
| E4 | sim | gravar troca o arquivo inteiro de uma vez; no jogo, 3 mortes com F5 repetido (23, 18 e 18 gravações), QUICK.DAT inteiro nas três e nenhum resto; saves reais dela não usados; o save guarda a posição no roteiro (0x468744) e na montagem atual nenhum comando muda de posição (comando 05): em 2026-12-23, dois saves do exe japonês (começo do jogo) abriram na montagem inglesa, com andar, entrar na casa, trocar de mapa ida e volta, automático, F5 e F9; save japonês do meio da história: não há um para testar | alta |
| E5 | sim | código 0 no X da janela, no "Exit" do título e no Alt+F4, também durante um salvamento (seção 2.12) | baixa |
| E6 | não provado, falta ver a caixa | registro em `gagharv_runtime.log` e queda guardada em `gagharv_crash.log`, provada com queda provocada (seção 2.5); caixa em inglês para exe desconhecido, Direct3D que não abre e pasta sem escrita: da base, provocadas só no ed3 e só vistas no registro | baixa |
| E7 | não provado | não testado pela Steam | baixa |
| F1 | não | percurso em inglês por roteiro (seção 2.11): cerca de 60 mapas, lojas, hospedagens, guilda, 16 livros, mapa-múndi, batalhas com técnica, vitória, subida de nível, derrota, encerramento e créditos, sem defeito do mod; os três vídeos inteiros; falta jogar a história em ordem | alta |
| F2 | não | saves de meio e de fim montados, gravados e carregados (seção 2.11); faltam saves de partida jogada | média |
| F3 | não provado | os três vídeos tocam inteiros, no tempo certo, e podem ser pulados (seção 2.6); falta ouvir o som, janela visível e controle real | alta |
| G1 | não provado | instalador é de outra etapa (`tools/install.py`, de outro agente) | média |
| G2 | não provado | a DLL confere os bytes do exe antes de mexer; exe diferente não testado | baixa |
| G3 | não | manual não escrito | baixa |
