# 白き魔女 (ED3, Falcom, Windows 2007): formatos

## Estado
- Extração: 843 cenas, 19218 linhas, 348318 letras japonesas.
- `insert.py --check` passa: (a) sem mudar texto, 23 arquivos iguais e 609 roteiros regravados iguais; exe com 332 textos e 390 ponteiros.
- (b) 19218 textos longos relidos iguais, 595 roteiros com os mesmos comandos e alvos, 1612 páginas a mais.
- (c) quebra, página e recusa de campo.
- Visto no jogo (2026-12-22, `work/teste/fotos/ed3_v2_*.png`): abertura em inglês, país, escolha de 40 letras, fala em duas páginas, moradores, menus, itens, livro, status, loja.
- Visto no jogo: gravar e carregar sem travar, save do original carregado, batalha com vitória, save em 2 mapas e automático.
- `x_paises_005` a `x_paises_008` (país só em kana estreito) entraram depois do corte dos lotes: faltam em `work/lotes/ed3`.
- Não visto no jogo: capítulos 1 a 8, magia, aviso com 3 inimigos, subida de nível, nome trocado de `c0_000_np_003`.
- Próximo passo: traduzir os lotes e as 4 linhas acima.
- Depois: redesenhar as imagens de `ed3_imagens.tsv`. A narração da abertura e a do final são imagem, não texto.

## Como rodar
- `python -X utf8 -I tools/ed3/extract.py [JOGO [SAÍDA]]`: cenas e manifesto, cerca de 20 s.
- `python -X utf8 -I tools/ed3/insert.py TEXTOS SAÍDA`: TEXTOS é um `.json` {id: texto} ou uma pasta com vários.
- `python -X utf8 -I tools/ed3/insert.py --check`: provas (a), (b) e (c), cerca de 90 s.
- `python -X utf8 -I tools/ed3/leftover.py 0,1,2` (ou `exe`, `outros`): varredura de sobras em japonês.
- `python -X utf8 -I tools/ed3/images.py`: 39 PNG em `work/img/ed3`.

## Cenas e contagem
- `cN_EEE_tipo`: N = capítulo (0 prólogo, 1 a 7, 8 final), EEE = entrada no pacote. Ordem: capítulo, depois ordem do disco.
- A ordem do disco não é garantia de ordem da história. As condições estão em `notes` (F flag, M memória, V variável).
- `ev` = eventos e gatilhos (cutscene). `np` = fala ao conversar (dialogo). `bt` = batalha. `tx` = texto direto.
- `w_` = pacote 12 (itens, livros, magias, mapa-múndi). `x_` = exe. `y_` = nomes, monstros e lugares sem repetição.
- cutscene 12279, dialogo 5438, nome 670, ui 201, mapa 186, item 155, livro 113, monstro 82, habilidade 50.
- batalha 21, sistema 14, missao 9 (títulos de capítulo), credito 0 (os créditos são imagem: DT14/0317).
- 2647 linhas trazem "igual a <id>" em `notes`.

## Contêiner e pacotes
- `LB DAT`, lido por `tools/lbdat.py`. Id de arquivo = pacote << 12 | entrada. Tamanho = posição seguinte menos a própria.
- Entrada vazia com posição precisa manter a posição (tabela em memória 0x465C48).
- DT00 a DT08: prólogo, capítulos 1 a 7 e final. DT12: itens, aliados, livros (0103–0110), magias (0111), mapa-múndi (0112).
- DT13: abertura e título. DT14: final. DT15: molduras e mapa-múndi. DT16 a DT20: visões. DT21: 3 BMP da equipe.
- DT11: efeitos, RIFF WAVE com XOR 0xA8. DT09 e DT10: PCM 44,1 kHz estéreo 16 bits, cabeçalho diferente; uso não descoberto.
- DT22 (2,7 GB) só existe no disco.

## Máquina de roteiros
- Tabela 0x459094, comandos 0x01 a 0xA8 (0x9F nulo). Execução 0x43C870 (de um ponto) e 0x43C960 (do início).
- Ponteiros u16 relativos ao início do roteiro, base em [0x4CA524]. Tamanhos de todos os comandos: `OPS` em `tools/ed3/ed3fmt.py`.
- Letras de `OPS`: b 1 byte, w/p/S/D 2 bytes, o operando, e expressão, t/m/q/u texto até 00, n contagem + bytes.
- Operando (0x438BD0): < 0x60 número; 0x80 e 0xA0 memória de 1 e 2 bytes; 0xC0 número de 13 bits; 0xE0 u16. Memória 0x4C43AC.
- Expressão (0x438C90): pós-fixa até 00; 01 flag, 02 a 05 comparação, 06/07 lógica, 08 a 10 conta, 11 variável do personagem, 12 a 1A atribuição.
- 01 se/senão, 02 salto, 03 escolha por valor, 07/0E/21 chamada, 0A/0B flag, 28/64 fim.
- 0F texto até 00 (0x439960). 10 abre caixa, 11 espera, 31 limpa, 1F caixa em cima, 20 embaixo, 54 posição livre.
- 12 nome de quem fala por ponteiro (0x42C850), 13 por índice (0x452B20), 15 nome no próprio comando.
- 3B menu, 57 lista de marcar, 5C ação, 63 menu de batalha, 34 a 36 loja, 14 troca de mapa.
- 30/5B/96 batalha, 90/91 inimigo, 94 nome do grupo, 95 música, 5F roteiro auxiliar (livros).
- Cabeçalho do mapa: +2 peças, +4 combinações, +6 música, +8/+A/+C código, +E NPC, +12 movimento, +14 conversa, +16 gatilhos, +1A nome.
- Cabeçalho da batalha: +2 vitória, +4 início, +6 nomes dos inimigos, +8 ações, +A formações.

## Códigos no texto (0x42CB70, tabela 0x42CFD8)
- 01 = {N}. 02 (0x42CCAF) mostra a seta, espera o botão, limpa o texto e segue na mesma fala, com o nome mantido.
- 03 = página nova sem esperar. 02 e 03 separam linhas do extrato e não aparecem no texto.
- 09 {LIMPA} apaga a caixa inteira e o nome: depois dele cabem 4 linhas.
- Cor continua de uma página para a outra; nome e cor não precisam ser repetidos depois do 02.
- 04 {ITEM}, 05 {PRECO}, 06 {MEIO_PRECO}, 07 {NUM}, 08 {MAGIA}, 09 {LIMPA}.
- 0A/0B/0C {F16}/{F24}/{F32} tamanho da letra. De 0D em diante, cor: {xNN}.
- {x18} nome e título; {x14} som e narração (585 usos); {x1F} 170 usos; {x12} erro.
- A2/A3 trocam katakana e hiragana de meia largura e continuam na página seguinte; `insert.py` trata (26 páginas).
- `%w`, `%c`, `%s`, `%d` só em textos do exe; `insert.py` recusa se mudarem. `|` não pode ser desenhado.

## Fonte
- Letra ASCII: 8×16, 1 bit, no exe em 0x44EE1C. Avanço fixo de 8 px: `add eax,8` em 0x4292F0, 0x429B43 e 0x429BC2.
- Japonês: fonte do Windows (GDI) ＭＳ ゴシック, nome em 0x454808, charset 0x80, objeto 0x4B20F0 criado em 0x41E460.
- Tamanhos 16, 24 e 32; desenho por TextOutA num bitmap de 1 bit, cache de 0x200 letras; avanço 16/24/32 (0x429200).
- Sem largura proporcional. O exe não tem acentos do português na fonte ASCII: fonte a desenhar.

## Caixas e limites
- Caixa 432×104 px. Texto em x=80, y=60 ou 260. 384 px por linha = 48 letras ASCII ou 24 japonesas.
- 4 linhas de 20 px; 3 quando há nome de quem fala. O motor quebra por letra, não por palavra.
- Na 4ª linha o {N} vira página nova, igual ao 02.
- Fala, narração, livro e descrição usam a mesma caixa. Livro e narração sem nome: 4 linhas.
- Fala que continua na mesma caixa (0F depois de 0F sem 10, 11, 12, 13, 15, 1F, 20, 54): 450 casos; `F.follows` acha.
- Descrição de item e magia: 3 linhas, a primeira das 4 é o nome.
- Etiquetas contam a maior largura: ITEM e MAGIA 16; PRECO, MEIO_PRECO e NUM 9.
- Fala e narração: tamanho livre em bytes. O roteiro inteiro tem teto (0x8000 no mapa, 0x4000 na batalha, já aumentado).
- Larguras por campo: `traducao/ed3/limites.json`, gerado pelo `extract.py` (`EXE_PARTS`, `box`, `CAT_BOX`); não editar à mão.
- `caixa=cAxB` nas notas = A colunas por B linhas. `max_bytes` = teto do campo na memória. `insert.py` recusa os dois.
- Nome de quem fala: 45 bytes (campo de 48 na caixa, com cor antes e depois), 1 linha.
- Nome de lugar: 12 colunas x 2 linhas no painel da direita, e 15 bytes antes do primeiro {N}.
- A primeira linha do nome de lugar é o título do save (16 bytes em 0x4C4CEC; a cópia em 0x437799 não confere tamanho).
- Capítulo: 12x2 no painel; em 0x453424 o {F16} é quebra de linha, não tamanho de letra. País: 12x1.
- Personagem: 12 bytes (centrado em campo de 16 por 0x43D8A0; maior que 12 escreve antes do campo).
- Item 16 colunas (janela de itens; campo de 22 bytes com cor). Magia 16 (campo de 30, `%-16s`). Inimigo 16.
- Aviso de inimigos: 64 bytes em 0x464788; 3 nomes de 16 e até 13 letras de frase. Janela 24 -> 26 colunas pelo `insert.py`.
- 0x452348 (`%c%sが現れた。`, um inimigo só) não é extraído; `insert.py` tira a frase da tradução de `x_batalha_003`.
- 0x4583FC (`x_menu02_022`): cópia de 20 bytes na pilha em 0x4275F7; o jogo escreve os algarismos nas posições 12 e 13.
- Por isso o rótulo da página tem até 11 letras e o `insert.py` completa com espaços até a posição 13. Era a trava ao gravar.
- 0x452384 e 0x452398: cópia de 18 bytes fixos em 0x40C631 e 0x40C773; ficam no lugar.
- 0x452910: campo de 21 bytes; o volume é escrito entre `< >`, na coluna 16. Rótulos com valor mantêm a coluna do original.
- Rótulos do status 6 letras (`%-7s`); ganho de nível 11 letras + valor em linha de 32 bytes; menus 6, 8, 10, 14, 16 ou 20.
- Opção de menu: 3B até 40 colunas (campo de 100 bytes), 57 até 29 (30), 63 até 18 (20), 5C até 6 (8).
- Janela de 3B, 57 e 63: a largura é um byte do comando; `insert.py` aumenta até caber a maior opção.
- Descrição montada pelo exe: 160 bytes na loja e na lista de magias, 256 no uso do item; aumentada para 512 e 768.

## O que o insert.py muda no exe
- Seção nova `.texto` (RVA 0xCF000) com os textos; 390 ponteiros passam a apontar para ela.
- 14 números aumentam memórias e uma janela (lista `GROW`), só quando há texto trocado.
- Também aumenta 3 memórias de descrição e a janela do aviso de inimigos.

## Quebra e página (insert.py)
- `width()` é a única medida de largura; `COLS` = 48. Letra proporcional na DLL muda só esses dois pontos.
- `wrap()` quebra entre palavras, mantém os {N} escritos na tradução (poema, canção, lista) e abre página com 02.
- `restore()` repõe {N} das pontas e da troca de cor, e o espaço que cola ou alinha; a tradução não precisa trazê-los.
- Menu do título (20 colunas): centrado pelo `fit()`.
- `fit()` trata campo de tamanho certo: recusa o que passa.
- Nome trocado do original: `RENAME`; トリタ村長 usa a tradução de トルタ村長.

## Save
- `ED3SDnnn.DAT` = 0xA00 bytes, cópia cifrada da memória 0x4C43AC a 0x4C4DAB, com soma nos 2 últimos bytes (0x437590).
- `ED3SD00_.DAT` = save automático: troca de mapa (comando 14), 30, 56 e 5B chamam 0x437730.
- Não guarda posição de roteiro: o ponto de execução vive só na pilha (0x43C870), e nenhum código grava ponteiro menos base.
- Ao carregar, o mapa recomeça pelo cabeçalho. Texto maior não quebra save antigo.
- Guarda texto em 0x920 (moedas Pia, Goa, ラピカ) e 0x940 (nome do lugar): save antigo mostra o lugar em japonês.
- `ED3SD200.DAT` = outro automático, gravado no mapa e antes da batalha.
- Campos: +0/+1 canto da tela, +6 a +0xD início do cabeçalho do mapa, +0xE número do mapa, +0x20 jogador, +0x40 NPC (32 bytes cada).
- Campos: +0x820 personagens do mapa + 1 (número errado faz o motor ler a tabela de movimento além do fim e cair).
- Personagem (32 bytes): +0 x, +1 y, +2 e +6 a +9 altura do chão (a mesma dos vizinhos; com outra o personagem some e não conversa), +5 desenho. Medido em jogo, 6 mapas.
- Campos: +0x890 itens (1 byte cada), +0x900 Pia.
- Leitor: `work/tmp/ed3/save.py`. Save de teste em outro mapa: `work/tmp/ed3/tele.py`.

## Nome do jogador
- Não há tela de digitar nome: nenhum comando achado. Nomes fixos na tabela 0x452B20.

## Faixas de fim de capítulo
- Cena: mapa de capítulo (005c, 1068, 2068, 3063, 4076, 5070, 6065); abre ao carregar um save nele.
- "…おわり" = 5 bonecos de 64×32; "次章…" = 4. Todos em y=58, x de 4 em 4 (linha 1 começa em 0x49, linha 2 em 0x4b). Boneco: +4 quadro, +5 vaga da folha.
- Listas de imagem do cabeçalho: 1ª = folhas de peças, 2ª = tabelas de quadros; registro (vaga, tamanho, DT<<12 | entrada).
- Quadro global = 8 × vaga da tabela + registro. Registro de 16 bytes: 4 colunas × 4 peças, de baixo para cima; valor = peça da folha + 1; 0 = vazio.
- Peça 16×16: cor 25 = letra, 26 = relevo, 31 = transparente. `images.faixas` (chamado por `insert.py`) redesenha as linhas `faixa` do `imagens.tsv`.
- Faixa visível até o ponto 26 dos 32 (borda rasgada embaixo).
- Texto: uma linha em inglês; se não couber, letra miúda numa fileira de peças (relevo só para baixo até corpo 13); só o fim do capítulo 3 usa duas linhas, usando os 16 pontos de folga acima. Orçamento de peças: 16 × vagas da folha. Altura do boneco (+2, +6 a +9) não muda a posição na tela.
- Bonecos do mapa de capítulo usam peças soltas da folha de peças (pontos vermelhos, nuvens): só reusar peça vazia ao trocar nomes.

## Nomes nos mapas de capítulo
- Mapa: entrada de u16 (128 colunas): combinação = valor>>6 (>= 256), 6 bits baixos são marcas. Combinação: 16 bytes de peças em camadas; peça 16x16; cor 31 = transparente.
- O nome está na peça de cima de cada célula; as sílabas japonesas são repartidas entre nomes. O jogo mostra só x 1024..2047, y 640..1279 (rolo em cima, mapa aberto embaixo).
- `images.py` (`nomes`, `poe_nomes`): uma faixa de 16 pontos por nome; dá peça e combinação próprias a cada célula e leva junto as cópias do rolo. Desenho: `tools/desenha_mapa.py`.

## Imagens
- DT13 e DT14: paleta de 1024 bytes (R, G, B, marca); imagem = u32 largura, u32 altura, 1 byte por ponto.
- DT15/0009: mapa-múndi 768×512, paleta 0010. Já traz nomes em letras latinas da própria Falcom.
- Países no mapa: Pholthia, Menarth, Chanom, Ambisch, Udor, Oldos, Phenthe, Ghidona. Região: Tirasweel. Fenda: GAGHARV.
- Outros: WITCH'S INLAND SEA, SILENT SEA, NEGAR ISLAND, ROTPHE ISLAND, LAKE RUPINAS, GIANT TRACKS.
- Cidades: ROUDO, RAGUNA, DEANE, RUDERA, AROZA, RAGPICK, DORUFES, NEERI, ARUDE, TEGURA, NELVA, TITUTA, TYUYELL.
- Cidades: SHIFOOL, DICE, DARTU, BOLT, IGUNIS, AMDERA, HAIZEN, HORUKU, GHIDONEL, BARAKA.
- Peças de mapa: 256 de 16×16, 8 bits, mais reduções. Mapa 128×80, u16 >> 6 = peça ou combinação de até 12 peças.
- Paleta das peças de mapa não descoberta: os 7 mapas em `work/img/ed3` saem em cinza.
- Com texto japonês: 7 mapas de capítulo, abertura, título, final, 3 desenhos. Lista em `ed3_imagens.tsv`.
- Créditos (DT14/0317): nomes da equipe não transcritos.
- Regravar: PNG com o nome de `work/img/ed3` em `traducao/ed3/imagens/`; `tools/junta.py ed3` grava junto do texto (`tools/imagens.py`). Prova: `python -X utf8 -I tools/ed3/insert.py --check d`.
- Cores: só as que a própria imagem já usa (outra vai para a mais próxima, com aviso). Mesmo tamanho. A paleta não muda.
- Abertura: `images.py --quadros` exporta os quadros 0202–0355 que aparecem e somem; cada um se regrava à parte, senão fica em japonês.
- Mapas: só se pinta onde há peça. Peça repetida tem de ser pintada igual em todos os lugares; as reduções das peças não são refeitas.
- DT21 e `falcom.bmp`: bitmap sem compressão. As demais entradas voltam comprimidas (`lbdat.squeeze`).

### Logotipos (onde aparecem)
Gerar: `tools/desenha_logo.py A|B|C` (versão ainda não escolhida); fundos sem letra em `work/tmp/desenha/fundos`.

| Lugar | Tamanho | Animação | No desenhador |
|---|---|---|---|
| DT13/0276-0295 | 452x72 | "The Legend of Heroes III" entra com brilho azul (já em latim) | não muda |
| DT13/0296-0324 | 452x72 | vira 英雄伝説Ⅲ e apaga sobre o relógio | título em latim parado; sai pela entrada ao contrário |
| DT13/0325-0355 | 364x168 | 白き魔女 surge sobre o relógio (0325 já com o japonês fraco) | logotipo com a força e o desfoque de cada quadro; paleta DT13/7 (a do jogo); fundo limpo: recorte de 0275 em 128,104 |
| DT13/0641 | 640x240 | tela de título; 3ª linha é o copyright | logotipo e copyright |
| DT13/1057-1093 | 352x180 | logotipo surge sobre a floresta (fundo limpo: recorte de 1055 em 136,6) | igual ao 0325-0355; sem os brilhos do original |
| DT13/1094 | 304x16 | linha de copyright, branca no preto | copyright em inglês |
| `Ed3_win.exe` (ícone) | 32x32 | "ED3" em latim | não muda |

## Vídeos e animações
- Nenhum arquivo de vídeo na cópia do jogo. Abertura e final são quadros de imagem (DT13 e DT14).
- DT16 a DT20: 300/533/606/772/688 quadros de 256×149, comprimidos um a um. Cerca de 10 por arquivo vistos: sem texto.
- O exe também procura `MOVIE\ED3_DTnn.DAT` (0x4585F0). Som das animações: não descoberto.

## História: respostas
- ラップじいさん: revelado em `c3_086_ev01_027` (cap. 3, ドッタの砦). モリスン diz o nome ミッシェル・ド・ラップ・ヘブン.
- Pistas antes: `c0_014_ev_011` (大魔法使い). Depois: `c8_130_ev_010`, no fim, ele confirma que já foi ao 異界.
- O nome completo só aparece nessa linha em todo o texto.
- ガガーブ: `c0_044_ev01_034`, `c6_038_ev_005/006/009`, `c7_041_np02_011`, `c8_000_ev_006`, `c8_019_ev02_040`, `c8_075_ev01_022/024/029/030`, `c8_130_ev_006`.
- `c8_075_ev01_030` revela que a fenda ガガーブ é a marca de uma ラウアールの波 antiga.
- 大蛇の背骨: `c3_000_ev_002`, `c3_022_ev02_005` (lenda do gigante e da serpente), `c8_130_ev_006`, `y_mapas02_026`.
- Os dois nomes também em imagem: DT13/0212 e DT14/0052; ガガーブ ainda em DT14/0174.
- エル・フィルディン e ヴェルトルーナ: nenhuma ocorrência no texto extraído.
- O original grafa ガガーブ暦 uma vez (`c0_044_ev01_034`) e ガガーブ歴 nas outras.

## Para modernizar (só descrição)
- DirectDraw, tela cheia 640×480, 8 bits com paleta (0x41F95F). Desenho em 0x440990. Janela do mapa: cerca de 512×320.
- Camadas do mapa: até 12 peças por célula. Personagens: tabelas de peças de 128 a 512 bytes.
- Trava de velocidade por timeGetTime: 0x43EA70 marca o prazo (n × 16 ms) e 0x43EA90 espera; 0x43EB40 e 0x43EB80 o mesmo com fração.
- Troca de tela limitada a uma a cada 16 ms (0x440A37 a 0x440A7A). Mensagens do Windows em 0x41F5F0.
- FRAME=4 no INI: efeito exato não descoberto. Função única do laço principal: não descoberta.
- Entrada: DirectInput e joyGetPosEx (0x4209BD). Som: DirectSound.
- Música: `WAVE\ED3xxxDA.WAV` (PCM 44,1 kHz) ou `MIDI\ED3xxxGM.MID` por MCI (mciSendCommand; volume medido pela DLL, `docs/modernizacao_ed3.md`).
- Opções: `SAVEDATA\ED3_CFG.INI`. Saves: `SAVEDATA\ED3SD000.DAT` ou `Application Data\FALCOM` via `fsetup.dll`.
- Disco: 0x438840 procura `ED3_XP\ED3_DT22.DAT` no início. Nada foi removido.

## Fora da extração
- Texto sem caminho até ele: DT00/0002@0BA2, DT02/0028@010A, DT02/0050@13E6, DT05/0083@02AB e cerca de 17 nomes sem uso.
- Exe: nome da fonte, letras do cache, duas tabelas de kana, e a ficha de versão (UTF-16) do Windows.
- MIDI: título interno de 6 músicas, não exibido. Imagens e sons: só ruído na varredura.
- Disco: `FSetup3.exe`, `FALCOM.INF`, `SaveFolderUtility` têm japonês, mas são instalador e utilitário.
