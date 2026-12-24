# 英雄伝説V 海の檻歌 (Falcom, Windows 2007): formatos

## Estado
- Extração e reinserção prontas: 33283 linhas, 1247 cenas, 37293 lugares.
- Prova (a): texto original regravado dá todos os arquivos idênticos byte a byte (`insert.py --check`).
- Prova (b): 28322 textos no tamanho máximo do campo relidos iguais; 149720 endereços continuam no mesmo comando ou texto.
- Prova (d), `--check` letra c: quebra entre palavras, página, título, linha em branco e colunas do menu.
- Prova (c): varredura feita, sobras na seção "Fora da extração".
- Quem fala: segue o fluxo do roteiro; 4 falas incertas; 13665 de 22962 textos (opções na conta) executados com sorteio nos desvios, 0 divergência.
- Imagens: 97 com texto japonês em `work/img/ed5`, lista em `ed5_imagens.tsv`. Só exportadas; falta quem as regrave.
- Jogo aberto com a tradução de teste (2026-12-22): exe aumentado, `.trad` e textos maiores rodam. Fotos `work/teste/fotos/ed5_v2_*.png`.
- Visto no jogo: título, início do jogo novo (`c0_m024_03_001` a `_031` em inglês; `c0_m007_07`, `c0_m007_08`, `c0_m024_10`, `c0_m312_01`, `c0_m024_09` com texto de enchimento), 3 moradores, casa, menu, itens, status, livro, gravar, carregar.
- Visto só por atalho posto na cópia de teste: fala em duas páginas, escolha, loja, batalha até o fim.
- Não visto: loja "Cash", falantes corrigidos (`FALANTE`), capítulos 1 em diante, Ed5_cfg.exe.
- Próximo passo: dar forma curta aos cerca de 110 nomes da bíblia que passam do limite (seção Limites) e traduzir.

## Como rodar
- `python -X utf8 -I tools/ed5/extract.py`: cenas e manifesto (10 a 15 s).
- `python -X utf8 -I tools/ed5/insert.py --check`: provas (a), (b) e (d), 30 s.
- `python -X utf8 -I tools/ed5/insert.py TEXTOS.json PASTA`: grava só os arquivos mudados.
- `python -X utf8 -I tools/ed5/speaker_check.py 40`: executa o roteiro e confere quem fala.
- `python -X utf8 -I tools/ed5/images.py --texto`: PNG das imagens da lista. Sem argumento: todas (668), em `work/tmp/ed5/img`.
- `python -X utf8 -I tools/ed5/sweep.py [PASTA]`: procura japonês fora do que foi extraído (3 min).

## Teste no jogo
- Menu de depuração do próprio jogo: byte 0x4D692C = 1 (`liga:d692c,1` em `tools/play.py`, a cada partida) põe "Debug" no menu.
- Debug tem: mapa, colisão (Off atravessa parede), inimigos, itens, dinheiro, nível, música. Fica em japonês.
- `esc` abre o menu. Título e sair começam em "No". A abertura do jogo novo dura cerca de 3 min.
- "Continue" com dado suspenso: "Yes" volta ao último estado; "No" abre a última vaga usada.
- `foto:` prende o `play.py` se o jogo travou: usar `quadro:`.

## Cenas
- `cN_mEEE_NN`: N = capítulo, EEE = entrada do ED5_DT00, NN = parte de até 40 linhas.
- Capítulo: 0 = prólogo, 1 a 7, 8 = final, 9 = sem capítulo achado (147, 151, 161, 162, 167, 231).
- Critério: menu de teste do mapa 152, que salta para cada capítulo; os outros mapas pegam o vizinho mais perto pelas ligações (14 e 5F).
- O critério é aproximado: mapa visitado em vários capítulos fica no primeiro achado. A ordem fina vem de `V[..]` e `F[..]` na nota.
- `a_` nomes e inimigos; `s_` lugares, lojas, itens, magias, livros, monstros; `x_exe_` e `x_cfg_` programas.
- Nota de cada linha: arquivo/entrada@posição, categoria, limite, quem dispara, condição, página.
- "sem uso achado" (327 linhas): o texto existe, nenhum caminho até ele foi achado.

## Texto
- Byte de meia largura (A1 a DF) = hiragana. `｢` (A2) liga katakana, `｣` (A3) volta. O resto é CP932.
- O modo katakana atravessa linha e página da mesma mensagem e zera na mensagem seguinte. `game.py` cuida disso.
- 01 `{N}` linha; 02 = página (vira outra linha da cena); 03 `{CLR}` limpa; 04 `{NEW}`; 0D `{WAIT}`.
- 06 `{ITEM}`, 07 `{GENT}`, 08 `{RIL}`, 09 `{NUM}`: valor posto pelo motor.
- 0A `{S20}`, 0B `{S28}`, 0C `{S36}`, 0E `{S16}`: altura da linha. 0F a 1F `{C0F}` a `{C1F}`: cor.
- `@` troca para a letra 8 x 8 e `|` para o modo de um byte por letra: `insert.py` recusa os dois. Byte 80 muda o modo; efeito não descoberto.
- `insert.py` recusa: `{N}` em campo de uma linha, página nova dentro de uma linha da tradução, e texto maior que o campo (seção Limites).
- `insert.py` quebra entre palavras (`quebra`, `monta`); a largura sai só de `largura` em `tools/ed5/game.py`. `{N}` escrito na tradução fica.
- `recua`: linha que o original afasta com espaços (assinatura, つづく, verso) sai afastada de novo.
- Repõe os `{N}` de enfeite: depois do título `{C14}`, linha em branco do começo e do fim, se couberem.
- Página a mais: no `{N}` com y >= 60 o motor (0x467200) espera o botão, limpa e segue com o mesmo nome. Não precisa de comando.
- Mensagem 0F seguida de outra 0F sem 10, 11, 2B, 12, 13 ou 15 no meio continua na mesma linha (151 casos): `seguidas` conta a coluna e põe o espaço.

## Quem fala
- Janela 0x6B9820; bit 2 de 0x6B9898 = caixa com nome. Ligam: 12, 13, 15 (0x467B33).
- Apagam: comando 10 (0x466B00), comando 2B (0x466B80) e o código 04 `{NEW}` (0x467548), que refaz a caixa. `{CLR}` mantém o nome.
- 07, 0E, 21 e 5F rodam na hora, na mesma janela: a sub-rotina herda o nome e devolve o que deixou.
- `{NEW}` é o equivalente do {x14} do ED3: dali em diante a fala fica sem falante.
- Texto que começa em `{C13}` ou `{C14}` é narração, carta ou aviso: sem falante. Em 22 deles o original deixa um nome na caixa; a nota diz qual.
- "falante incerto: A/B" (4): `c0_m336_02_022`, `c1_m004_13_011`, `c3_m222_05_025`, `c4_m245_05_018`.
- 9 falas também podem sair com a caixa sem nome; ficou o nome.

## Pacotes
- `LB DAT` (`tools/lbdat.py`). Id do motor = pacote << 12 | entrada. Carregador 0x41D8E0, descompressor 0x499440.
- DT00 roteiro (335 de 400 entradas), DT03 batalhas (108), DT09 menus e livros (43), DT05 efeitos WAV (250).
- DT01 peças de mapa e montagem, DT02 personagens e letreiros, DT04 inimigos e magias, DT06 mapas de fundo (473).
- DT07 abertura, DT08 final, DT10 logotipo: outro formato (seção Imagens).

## Roteiro (DT00)
- Mapa, cabeçalho u16: 00 e 02 peças e montagem (DT01), 06/0A/0C/0E código, 10 personagens (18 bytes), 12 quantidade.
- 14 movimento e 16 conversa (u16 por personagem, 8000 = nada), 18 gatilhos (18 bytes, código em +10), 1A quantidade, 1C lugar, 1E nomes.
- Depois do cabeçalho: ligações de 32 bytes. Nome 0 é interno; o comando `12 n` mostra o nome n+1.
- Biblioteca: começa com `03 80`, ou é a entrada 147. Chamada pelo comando 5F.
- Batalha (DT03): 02 e 04 código, 06 lista de nomes dos grupos, 08 e 0A posições. Comando 94 troca o nome do grupo.
- Tamanho de cada comando 00 a 9A: tabela `OPS` em `tools/ed5/script.py`, lida do motor (despacho 0x4C0278).
- Principais: 01 se/senão, 02 salto, 03 escolha por valor, 04 conta, 07 e 21 sub-rotina, 0F mensagem, 10 fecha, 11 espera.
- 0F mostra sem esperar; 11 espera o botão e segue; 10 espera e fecha.
- `14 f mm mm LL dd` troca de mapa: mapa u16, ligação, direção.
- `30 T 3` e `5B T T 3` batalha: T = sinal ligado na vitória. Com o sinal já ligado, não há luta.
- `36 T`: 1 chance em 3 de apagar o sinal (o inimigo volta). `37 n` abre a loja n (0x47D670).
- `3B a L R 0 opções`: a = variável do resultado, L = largura, R = linhas. R maior que o número de opções trava em 0x456B38.
- Janela da 3B: sempre no centro e no alto (0x47D9B0), x = 32 + 8 x ((68 - maior opção) / 2), por cima da fala. `insert.py --check` letra d confere.
- 12, 13 e 15 nome na caixa; 14 troca de mapa; 30 e 5B batalha; 3B escolha; 85 lista grande; 6F letreiro (só na entrada 167).
- Contas em pilha (0x47B2A0): C0+ constante, 80 a BF memória, 60 fim, 61 testa sinal, 72 a 7A guardam na memória.
- 0B liga um sinal e devolve 1 só na primeira vez: é o "primeira vez (F[n])" das notas.
- Endereços são u16 na entrada: cada uma tem de caber em 64 KB. O pior caso do teste coube.
- Memória do roteiro: um bloco de 0x17000 (0x42ADAA): mapa até 0xF000, batalha em +0xF000, biblioteca em +0x13000.
- Texto maior que isso: `insert.py` aumenta o bloco e move batalha e biblioteca (`ROOM`). No teste, 15 entradas pediram.
- Teto de 64 KB por entrada: a mais apertada é DT00/140, que aceita até 2,8 letras em inglês por letra japonesa; depois DT00/4 (3,4) e DT09/15 (3,5).
- 3B e 85: o 2º número é a largura do menu (texto + 2). `script.py` recalcula quando uma opção muda.
- Saves: o arquivo é uma cópia de 0x7070 bytes do estado (0x6A6BD0), embaralhada. Ao carregar (0x480784) o mapa é relido do pacote; não achei no código posição de roteiro guardada.
- Saves, teste no jogo: gravação do jogo original aberta na versão traduzida, e gravação de uma versão aberta em outra com textos de outro tamanho: os moradores falam certo. Os comandos não precisam ficar no lugar.
- Troca de falante errado do original: `FALANTE` em `tools/ed5/insert.py`.

## Tabelas
- DT09/0 lugares (124); /7 falas de loja (0 a 49) e descrição de itens (50+n); /8 descrição de 200 magias.
- DT09/15 livros: 人形の騎士 (22 volumes), 詐欺師フロード (12), 水底のメロディー, 闇の太陽, 泥湖の原生生物, キメラの研究.
- DT09/30 caderno de monstros: 200 fichas de 29 bytes, nome fixo de 12 bytes em +9.
- Exe: itens (56 bytes) perto de 0x4B3B0C; magias (16 bytes) perto de 0x4BAFxx; nomes fixos em 0x4B3610.
- Exe: texto que cresce vai para a seção nova `.trad` (gravável) e os ponteiros são trocados.
- Exe, falsos textos fora da extração (`Exe.FAKE`): 4BF5DC, 4BF750, 4BF754, 4BF758, 4BF7D4, 4BF7E0, 4BF7E8 (tabelas de ponteiros), 4C052C (ponteiros de código), 4BF800 (desenho da seta). Os números deles ficam vagos.
- Exe 0x469A2C: código com os mesmos bytes do endereço de um texto; não é referência (`NOT_REF`).
- Exe 0x4C0170 (dados de save estragados): copiado sem ponteiro, limite 35 bytes. Símbolos de elemento (4BF2B8, 4BF2BC e os itens 風 闇 光 水): o motor lê as 2 primeiras letras (0x42DFC0).
- Ed5_cfg.exe: textos soltos e a janela 101 (com listas), todos regraváveis.

## Letras
- Japonês: Windows GDI, 16 x 16, peso 400 (CreateFontA em 0x427D00). ＭＳ ゴシック e ＭＳ 明朝 (0x4BF124 e 0x4BF118); qual tela usa cada uma: não descoberto.
- Outros tamanhos criados na mesma rotina: 24, 32 e 12. O contorno é feito pelo motor a partir da letra de 1 bit.
- ASCII: desenho 8 x 16 de 1 bit dentro do exe (0x4ACD2C), rotina 0x456810.
- Largura fixa: avanço de 8 pontos em `add eax,8` (0x456B0E). Letra proporcional pede mudar aqui.
- Letra 8 x 8: DT09/5. Mensagem: 0x467200, códigos 0x467898. Texto formatado de menu: 0x456B80.

## Caixas
- Fala: janela 448 x 104, texto a partir de x = 120, cerca de 50 letras ASCII por linha.
- 4 linhas sem nome, 3 com nome. Quem quebra a linha é o roteiro; o motor só vira a página ao passar de y = 60.
- Largura não é cortada nem quebrada pelo motor. O original tem linhas de até 60, comum até 48. `insert.py` usa 48: a marca de página fica em x + 384.
- Nome na caixa: maior original com 28 letras, limite do espaço 45 bytes.
- Escolha 3B: até 99 bytes por opção, maior original 56 letras. Lista 85: 8 linhas à vista, até 32 opções.
- Livro e fala de loja usam a mesma janela e o mesmo motor da fala (0x466730): 48 letras, página automática.
- Descrição de item e de magia: janela própria de 52 x 4 (0x414530), 50 letras; sem página automática, contando a linha do nome.

## Limites
- `traducao/ed5/limites.json`: [letras, linhas] por categoria ou por `caixa=` da nota. `tNNxM` = janela do exe.
- Fonte única no código: `campo` (roteiro e DT09), `Exe.BOX` (janela) e `Exe.ROOM` (bytes de memória), em `tools/ed5/game.py`.
- Nome de falante: 45 bytes. Nome dos 22 personagens fixos (moldura de baixo e tela de experiência): 14.
- Item: 16 (listas de equipamento e loja têm 19, com 3 do ícone). Magia e técnica: 20. Lugar: 16 (o save copia 16 bytes, 0x47A6B0). Grupo inimigo: 14. Caderno de monstros: 12.
- Escolha: 66 letras e 99 bytes. Letreiro 6F: 48.
- Rótulo com valor (4BF6A8 a 4BF7A0 e 4BF814 a 4BF970): o motor escreve o valor na coluna 14. Traduzir "rótulo  valor", com 2 espaços; `insert.py` alinha. Rótulo até 13; valor até 6 ou 8.
- 0x4BF500 (página): o motor lê 16 bytes e escreve o número nas colunas 12 e 13. Até 11 letras.
- Textos com `%`: sem `caixa=` na nota, porque `lote.py` não sabe contar o valor; `insert.py` confere.
- Nomes da bíblia acima do limite, cerca de 110: itens 16, lugares 16, magias e técnicas 20, inimigos 12. `insert.py` recusa. Ex.: Puppet Knight Vol. 22, Melherose Entry Stamp, Song of Love: Awakening.
- `lote.py` tira os espaços das pontas dos `x_exe_*`; `Exe.fit` os repõe ou centra (menu do título e "Joystick" sempre no centro).
- Entrada de nome: não existe tela achada. Os nomes são fixos (0x4B3610). A lista de kana de 0x4BED10 só adianta o desenho das letras (0x4283D0).

## Imagens
- DT07, 08, 10: índice de 28 bytes (nome 20, tamanho u32, posição u32). `.bmp` = bitmap de 8 bits.
- `.mmv`: `MV`, largura u16, altura u16, 256 cores (B, G, R, 0), depois quadros `u32 tamanho, dados`. Leitor 0x472580.
- Dados: FC n pula; FD cor n repete; FE copia de trás e FF da frente (3 bytes: distância 12 bits, tamanho 12 bits); resto = ponto.
- DT09/10 a 42 (quase todas): 1º bloco 256 cores, 2º bloco u32 largura, u32 altura, pontos de 8 bits.
- DT02 e DT04: células de 16 x 16, 16 por linha; entradas que começam com o u16 0x7FF são a montagem. Cores 96 a 255 vêm de DT09/16.
- DT01: 80 cores (R, G, B, 1) soltas, cores 16 a 95, e depois 2048 células de 16 x 16. A entrada par do mapa é a montagem (24 u16 por peça).
- Nome de música (DT02/565 a 585): o jogo mostra só as células 16x16 listadas na montagem DT02/595 a 615 (imagem + 30), 16 colunas de 8 vagas, as 4 primeiras = linhas 3 a 0. Lista vinda do exe (0x4B3384 imagem, 0x4B3488 montagem, por faixa). `images.montagem` a refaz conforme o desenho (256 pontos disponíveis); visto no jogo em 2026-12-23.
- Traduzir desenhando: títulos de capítulo, nomes de música, balões e ícones da batalha, resumos de capítulo, créditos, abertura e final.
- Ícones de estado (眠 毒 乱 縛 凍) têm 16 x 16: não cabe palavra em inglês.
- Placas de mapa: 釣 (várias), 具 (mapa 148), 武 具 宿 酒 (mapa 167).
- Regravar: PNG com o nome de `work/img/ed5` em `traducao/ed5/imagens/`; `tools/junta.py ed5` grava junto do texto. Prova: `python -X utf8 -I tools/ed5/insert.py --check`.
- Cores: só as que a imagem já usa (`.mmv`: as de qualquer quadro). Mesmo tamanho. A paleta não muda.
- `.mmv`: o PNG tem 2 quadros empilhados; o trecho redesenhado vale para todos os quadros daquela metade (perde o borrão de entrada ali). Pintar as 2 metades.
- `.mmv` quadro a quadro: `images.py --quadros` exporta `<nome>_qNNN.png`; o que for posto na pasta vale só para aquele quadro.
- DT02 de cor emprestada: as cores do PNG são falsas; pintar com elas. Entrada comprimida: até 0x40000 bytes.

### Logotipos (onde aparecem)
Gerar: `tools/desenha_logo.py A|B|C`; fundos sem letra em `work/tmp/desenha/fundos`.

| Lugar | Tamanho | Animação | No desenhador |
|---|---|---|---|
| DT07/sc03_bg2 | 640x480 | fundo da abertura, logotipo vermelho | fundo reconstruído (não há quadro limpo) |
| DT07/sc03_07.mmv | 2 telas 608x480 por quadro, 91 quadros | logotipo no preto, com brilho que corre | logotipo inglês com o brilho, os anéis e o triângulo de cada quadro (`desenha_logo.py`, função `brilho`). Na tela parada o jogo pinta o último quadro (x + 16) nos pontos vermelhos do `sc03_bg2`: as letras dos dois têm de coincidir |
| DT07/sc03_08.mmv | 320x84 | faixa de créditos, sem o logotipo | não muda |
| DT09/0041 | 640 de largura | tela de título com logotipo; o jogo mostra a 0016, a mesma sem ele, somando 192 a cada ponto | logotipo; subtítulo latino fica |
| DT09/0042 | idem, com moldura do menu; limpo em 0017 | parada | mesmo desenho do 0041 |
| DT09/0013 | 512x400 | faixa 白き魔女 na tela "49 anos depois" | não feito: é texto do III, sai pelo desenho de imagens |
| DT02/0526 | 256x256 (folha) | logotipo pequeno com contorno azul | logotipo |
| `ED5_XP.EXE` (ícone) | 32x32 | "EDV" em latim | não muda |

Cenas do final: logotipo não procurado nelas.

## Vídeos
- Não há AVI no jogo, embora o exe importe AVIFIL32. Abertura, final e logotipo são `.mmv` e `.bmp`.
- `.M` e `.W` (começam com `BI`): roteiro de tempo de abertura, final e logotipo. Só 2 bytes mudam entre os dois (nenhum no logotipo). Trilha por item do pacote: nome `00001.` (número do item), depois chaves; chave 12 = u32 quadro inicial, final, x0, y0, x1, y1 (tela 640x480).
- Textos verticais da abertura (`sc00_tx1`, `sc00_tx2`) são regravados deitados, com tamanho e lugar novos no `.M`/`.W` (`images.py`, `DEITADOS`, chamado pelo `insert.py`); O `.mmv` é opaco (o `sc00_tx2` leva o recorte do `sc00_bg.bmp`: tela = fundo deslocado de 32, -656 nos quadros do texto) e a paleta dele é ignorada: os pontos são índices da paleta da cena (`_p.bmp` ou o fundo, 176 cores). O exe não muda.
- 30 `.mmv` na abertura (até 640 x 480), 19 no final (até 640 x 200), 1 no logotipo (320 x 160). Há fundos mais altos que a tela (576 x 1400, 640 x 1263).
- Fala gravada: não descoberto (os WAV não foram ouvidos).

## Modernização (só descrição)
- Vídeo: DirectDraw, 640 x 480, 8 bits com paleta, tela cheia exclusiva (0x42A467, tenta 60 Hz) ou janela.
- Mapa: células de 16 x 16. Área desenhada (a caixa de texto tem 448 de largura) e número de camadas: não descoberto.
- Tempo: `timeGetTime` em passos de 16 ms (0x498F80 marca, 0x498FA0 e 0x499020 esperam). Opção "描画速度固定" no menu.
- Entrada: DirectInput, GetAsyncKeyState e joystick antigo (joyGetPosEx, 0x42C20E).
- Música: 98 WAV de 44,1 kHz estéreo (WAVEDVD), 97 MIDI (MIDI_GM) por midiStream, CD por mciSendCommand. Efeitos: DirectSound.
- Saves: `ED5_XP\ED5SDnnn.DAT` na pasta de dados do usuário (`\Application Data\FALCOM\`); lista de 20 x 10 = 200 vagas (0x47A6B0).
- Configuração no registro: `SOFTWARE\FALCOM\ED5_XP`.
- Leitura do disco ao abrir (0x42AF40 a 0x42B0BC): unidade de CD, nome do volume, tamanho de ED5_DT11.DAT (2,6 GB) e 1 byte dele. Nada foi removido.

## Ligação com ed4 e ed3
- アヴィン (181 falas) e マイル (90): prólogo (267), capítulo 2 (291), depois 6, 7 e final.
- ミッシェル (490) e トーマス (290): prólogo (208, 267), 4 (193, 269), 5 (189), 6 (013, 219, 233, 270), 7 (138 a 143) e final. ルカ (15): 267, 013, 135, 223.
- Navio: プラネトス (Ⅱ世号), 38 linhas. A grafia プラトネス não aparece.
- ルーレ: mapa 161 (sala de bastidores): "daqui a 50 anos eu viro o velho ルーレ". O mesmo mapa cita o Ⅲ.
- ジュリオ: nenhuma linha. ぢゅりお e くりす só como rabisco nas peças de DT01, sem uso.
- ガガーブ 16 linhas (208, 146) e imagens; 大蛇の背骨 15 (109, 208, 087, 269); エル・フィルディン 20 (208; 15 são descrição de magia, `s_magias_03`).
- ティラスイール 13 (140, 208, 138); ヴェルトルーナ 53 = este mundo. ラウアールの波: 270.
- Data do jogo: ガガーブ暦943 (DT02/179). Fecho: 白き魔女は海を越える (306 e DT09/13, "49th years later").

## Canções e poemas
- 幻のメロディー, a inscrição central: `c6_m271_01_007` a `_009`. Os versos usam nomes que parecem os das 24 músicas de ressonância: traduzir junto com `s_magias` e itens.
- 歌劇『水底の民』 (Leone Friedrich Richter): `c1_m004_19`, de 序曲 a 終曲; citações em `c1_m004_16`, `_18` e `c6_m133_10`.
- 水底のメロディー, texto de Leone repetido igual: `c0_m007_07`, `c0_m056_01`, `c0_m331_07`, `s_livro_40`; letreiro em `c9_m167_01`.
- Conto 魔法で起きた魔王: `c0_m056_02` e `c3_m081_13`. Inscrições: `c0_m088_01`, `c4_m266_01`, `c7_m143_09`.
- Nomes de músicas tocadas e a letra de 野いちご摘み: só em imagem (DT02/565 a 585 e 587).
- Títulos de capítulo repetem em DT02 (duas versões), DT09/32 a 39 e no texto do roteiro: usar uma tradução só.

## Fora da extração
- Só ASCII (2157): DUMMY, nomes internos `S_MPxxxx`, ON/OFF, `_`.
- Nomes de letra do Windows no exe (0x4BF118, 0x4BF124). ITEM316 e outros 6 de DT09/7 e "説明。" no fim de DT09/8: sem ponteiro.
- MIDI 064, 087 e 110: comentário interno do arquivo de música.
- Rabiscos dos desenhistas em DT01, 02 e 04 (まだ未完成す, 未セイサク, 共歩, 長老, ビンゼル): sem uso nas montagens de DT01 (52 e 66 não conferidos); em DT02 e 04 é dedução.
- Coincidências em som, imagem e código do exe: a varredura acusa, lidas por amostra, sem frase.
- Instalador, só no disco: FSetup3.exe e SaveFolderUtility.exe têm japonês; não rodam com o jogo. ED5_DT11.DAT: sem estrutura nas 400 amostras.

## Não descoberto
- Efeito de vários comandos do roteiro (o tamanho de todos é conhecido). Demais chaves do `.M`/`.W`. Camadas do mapa.
