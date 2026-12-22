# 白き魔女 (ED3, Falcom, Windows 2007): formatos

## Estado
- Extração e reinserção prontas: 843 cenas, 19214 linhas, 348300 letras japonesas.
- Prova (a): sem mudar texto, 23 arquivos iguais byte a byte e 609 roteiros regravados iguais.
- Prova (b): 19214 textos mais longos relidos iguais; 595 roteiros com os mesmos comandos e alvos de salto.
- Prova (c): varredura feita em todos os arquivos; sobras na seção "Fora da extração".
- Nada foi executado: jogo e instalador nunca abertos. O exe alterado pelo `insert.py` nunca rodou.
- Próximo passo: gerar uma cópia com poucos textos trocados e testar no jogo a seção nova do exe e a memória aumentada.
- Depois: redesenhar as imagens de `ed3_imagens.tsv`. A narração da abertura e a do final são imagem, não texto.

## Como rodar
- `python -X utf8 -I tools/ed3/extract.py [JOGO [SAÍDA]]`: cenas e manifesto, cerca de 20 s.
- `python -X utf8 -I tools/ed3/insert.py TEXTOS SAÍDA`: TEXTOS é um `.json` {id: texto} ou uma pasta com vários.
- `python -X utf8 -I tools/ed3/insert.py --check`: provas (a) e (b), cerca de 90 s.
- `python -X utf8 -I tools/ed3/leftover.py 0,1,2` (ou `exe`, `outros`): prova (c).
- `python -X utf8 -I tools/ed3/images.py`: 39 PNG em `work/img/ed3`.

## Cenas e contagem
- `cN_EEE_tipo`: N = capítulo (0 prólogo, 1 a 7, 8 final), EEE = entrada no pacote. Ordem: capítulo, depois ordem do disco.
- A ordem do disco não é garantia de ordem da história. As condições estão em `notes` (F flag, M memória, V variável).
- `ev` = eventos e gatilhos (cutscene). `np` = fala ao conversar (dialogo). `bt` = batalha. `tx` = texto direto.
- `w_` = pacote 12 (itens, livros, magias, mapa-múndi). `x_` = exe. `y_` = nomes, monstros e lugares sem repetição.
- cutscene 12279, dialogo 5438, nome 670, ui 201, mapa 182, item 155, livro 113, monstro 82, habilidade 50.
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
- 01 = {N}. 02 (espera e página nova) e 03 (página nova) separam linhas e não aparecem no texto.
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
- 4 linhas de 20 px; 3 quando há nome de quem fala. O motor quebra por letra, não por palavra: a tradução leva {N}.
- Na 4ª linha o {N} vira página nova. `insert.py` avisa quando passa da caixa.
- Fala e narração: tamanho livre em bytes. O roteiro inteiro tem teto (0x8000 no mapa, 0x4000 na batalha, já aumentado).
- Nome de lugar: 15 bytes antes do primeiro {N}; também é o título do save (campo de 16 bytes em 0x4C4CEC).
- Inimigo 16, magia 16, personagem 12, item 31 bytes. Magia e personagem: maior original, teto real não descoberto.
- Opção de menu 99 (3B), 29 (57), 19 (63). Duas mensagens de batalha (0x452384 e 0x452398) são fixas em 18 bytes.

## O que o insert.py muda no exe
- Seção nova `.texto` (RVA 0xCF000) com os textos; 384 ponteiros passam a apontar para ela.
- 9 números aumentam a memória de roteiros (lista `GROW`), só quando há texto trocado.
- Risco: se o save guardar posição de roteiro, save antigo pode falhar com roteiro traduzido. Não descoberto.

## Nome do jogador
- Não há tela de digitar nome: nenhum comando achado. Nomes fixos na tabela 0x452B20.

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
- Música: `WAVE\ED3xxxDA.WAV` (PCM 44,1 kHz) ou `MIDI\ED3xxxGM.MID` por midiStream (0x401F7D). mciSendCommand: uso não descoberto.
- Opções: `SAVEDATA\ED3_CFG.INI`. Saves: `SAVEDATA\ED3SD000.DAT` ou `Application Data\FALCOM` via `fsetup.dll`.
- Disco: 0x438840 procura `ED3_XP\ED3_DT22.DAT` no início. Nada foi removido.

## Fora da extração
- Texto sem caminho até ele: DT00/0002@0BA2, DT02/0028@010A, DT02/0050@13E6, DT05/0083@02AB e cerca de 17 nomes sem uso.
- Exe: nome da fonte, letras do cache, duas tabelas de kana, e a ficha de versão (UTF-16) do Windows.
- MIDI: título interno de 6 músicas, não exibido. Imagens e sons: só ruído na varredura.
- Disco: `FSetup3.exe`, `FALCOM.INF`, `SaveFolderUtility` têm japonês, mas são instalador e utilitário.
