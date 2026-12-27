# Modernização: ed5 (V, Cagesong of the Ocean)
Estado (2026-12-23): fase 1 feita; da fase 2, feitos: camadas e filtros por camada (A6, A12), texto em HD (A7, D8), histórico de falas (D7), salvamento rápido e automático (D3, D9), acelerar (D4), tema do menu (D5), som (D11), foto (D12), perfis (D10) e movimento suave (B5). A DLL abre o jogo sem o DVD na unidade, escondido e mudo, e chega à primeira fala. O exe não muda no disco.
Decisão dela, 2026-12-23: de fábrica, a letra original do jogo e o perfil Maximum; a letra em HD fica como opção desligada, em Sitka Text.
Próximo passo: ela aprovar o tema do menu e dizer se o Smooth motion agrada (seção 2.12); jogar um trecho contínuo (seção 2.13). B1 a B4, B6 e janela visível: só com OK dela.

## 1. Como rodar
- Compilar: `sh runtime/build.sh ed5`, sempre pela fila. Sai `runtime/ed5/build/ddraw.dll`.
- A DLL fica ao lado de `Ed5_xp.exe` na cópia de teste `work/dev/ed5`.
- Abrir, teclar e fotografar: `py -3 tools/play.py ed5 PASTA passos`. `GAG_OUT=2560x1440` simula a tela; `GAG_GAME_DIR` troca a cópia.
- Jogo já aberto: passo `vivo:ARQUIVO` e `tools/live.sh`.
- Autoteste sem jogo: `runtime/ed5/build/self_test.exe`.
- Conta do movimento suave: `runtime/ed5/tests/motion_test.cpp`, roda sozinha na compilação.
- Camadas: `GAG_LAYERS=1` no `play.py`; cada `quadro:nome` deixa também `nome.layers.png` (verde = cenário, vermelho = sprite ou desconhecido, azul = interface), `.scenery.png` (mapa sem personagens), `.raw.png` (quadro do jogo) e `.plain.png` (mesma imagem sem os filtros).

## 2. Medido
- Título, abertura, primeira fala, controle do personagem, menu, gravação e carregamento: vistos em foto no original.
- Entrar em casa e falar com morador: vistos na cópia de prova com texto trocado. Loja e batalha (começo, turnos e derrota): vistas em cópia de prova com o roteiro trocado. 
- Abertura (`.mmv`, por "New Game"): toca inteira com a DLL, em 128 fotos de 1,6 em 1,6 s, até o logotipo e a primeira cena com fala. Com save na pasta, o começo mostra só o logotipo da Falcom.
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
- Com os dois filtros em "Same as picture" (perfil Original) ou com o CRT ligado, o mapa é desenhado uma vez só e nada é anotado.
- Custo dos filtros em tempo de quadro: não medido. O mapa desenhado duas vezes entra nessa conta.
- Batalha chamada fora do lugar certo, ou sem o roteiro de entrada do mapa, trava em 0x4086BC (caminho do inimigo). Visto só com o atalho de teste, e igual na DLL anterior. Causa: seção 2.13.

## 2.2 Texto em HD (`runtime/ed5/src/text.cpp`, `runtime/common/hd_text.*`)
- Mesmo método do ed3: o jogo continua desenhando a sua letra; a DLL anota os pontos, tira a letra da imagem final e desenha a mesma em alta resolução.
- Objeto que escreve: 0x456530. Texto inteiro: 0x456B20, pelas tabelas 0x4AD92C e 0x4AD934 e por 3 chamadas diretas. Letra 8x16 e 8x8: 0x456810 (11 chamadas). Letra japonesa: 0x456570 e 0x457570.
- Fala letra a letra: 0x4571A0, chamada em 0x46781E. Legenda que surge aos poucos: 0x4577D0.
- Nome de quem fala e nome no meio da fala chegam em 0x456B20; a DLL separa pelo endereço de volta: 0x467B42 e 0x467CB7 (nome), 0x467675 e 0x4676DC (item, GENT, RIL).
- Superfície aberta: 0x6BB76C, largura da linha 0x6BB708. Só conta o que vai para a próxima tela ([0x6BB764] = [0x4D6950]).
- Com filtro ligado o mapa é desenhado duas vezes: na vez sem personagens nenhuma letra é anotada.
- Janelas da batalha ("... appeared.", "Wiped out") são desenhadas duas vezes, uma sobre a outra: letra que não muda ponto nenhum não é anotada de novo.
- Vida dos inimigos: letra 8x8 no jogo, tamanho normal em HD, no mesmo lugar.
- Uma linha só, com espaços na frente e no meio da janela (menu do título, nome do lugar): centralizada.
- Vistos em HD, em foto: título, pergunta de dados suspensos, fala, escolha, narração sem nome, legenda, menus, equipamento, itens, livro de música, pedras e magias vazias, táticas, sistema, gravação, loja, painel, nome de lugar e batalha.
- Fala com item no meio, escolha e legenda: vistas com roteiro de teste (`work/guardado/runtime/ed5_texto/fala.py` e `fala2.py`).
- Tamanhos vistos: 1920x1080, 2560x1440 e 3840x2160 (simulados), com e sem filtros.
- `hd_text=0`: 11 telas comparadas com a DLL anterior em 1920x1080; nenhum ponto diferente fora dos que o próprio jogo mudou (água, moradores).
- Continuam na letra original: números de dano (são imagem), setas e ícones, letras japonesas, narração da abertura (é imagem), título de capítulo no menu (é imagem).
- Limite: letra de uma fala coberta por outra janela, com texto novo por cima, aparece na letra original. A janela da escolha 3B abre sempre no centro, em y = 32 (0x47DA34), por cima da fala. A pergunta de descanso do mapa 18 abre longe.
- O original em japonês também cobre, em 4 destas 7 escolhas e nos 10 mapas abaixo (calculado, não visto no jogo): as letras de meia largura do roteiro saem na tela com 16 pontos. Correção, em 2026-12-23, do que esta seção dizia antes.
- Mapas 132 (2 escolhas), 142 (3) e 148 (2): a pergunta em inglês foi quebrada ou encurtada em 2026-12-23 e não encosta mais na janela, em foto (`docs/fotos_teste/ed5_5.png`).
- `insert.py --check` letra d recusa linha que passe do começo da janela, com 2 letras de folga.
- Mapas 18, 26, 56, 70, 109, 146, 149, 161, 162 e 191: falas quebradas em 2026-12-23, fotos em `docs/fotos_teste/ed5_6.png`. Só a do 109 foi encurtada: "Which article will you read?" virou "Read one?".
- Fala que não cabe ao lado da janela (56): fica inteira na página anterior, e a última página é uma linha só com o espaço largo U+3000. Só `{N}` no fim não limpa a caixa.
- Mapas 150, 153 e 154 (pôquer, roleta e vinte e um): nada mudou. A caixa da fala abre no meio ou embaixo e a janela não encosta, visto no jogo. Ficam em `LONGE`, fora da letra d.
- Cor: o degradê de 16 linhas do jogo (tabelas 0x4BFA3C, 0x4BFA7C, 0x4BFABC), por `hd::Ramp`.
- Fala e painel comparados com as amostras em `docs/fotos_fonte/ed5/`: só diferem os pontos que o próprio jogo mexe.
- Rótulos "LV.", "HP." e "MP." do painel: imagem no jogo (0x4970A0), escritos por cima em HD (`draw_labels`).
- "----" sai com os traços separados: o hífen de Palatino não encosta.
- Vistos também: magias e pedras cheias, subida de nível, vitória, derrota, caderno de monstros, livro de música, romances e livros, mapa de rota (é imagem), itens com quantidade, legenda no meio do surgimento.
- Nome seguido do sinal de vezes, ou de outra coluna (pedras, 0x455870): acaba 3 pontos antes do sinal ou do ícone que vem depois (`followed` em `start`).
- Sinal de fim de página: a linha cheia para antes dele, na 48ª letra.
- Corrigido na base em 2026-12-23: passadas 3000 letras novas, o nome, o HP e o MP do painel voltavam à letra original. Ao encher (`kMaxLetters`), sai primeiro a letra que não está à vista.
- Corrigido na base em 2026-12-23: letra solta de um texto antigo aparecia ao lado da fala seguinte. Causa: letras da mesma fonte no mesmo lugar batem em mais da metade dos pontos, e a letra velha debaixo da nova contava como vista. Agora só conta o que nenhuma letra mais nova ocupa, e a linha precisa ter 1/8 da tinta à vista.
- Conferido com um detector (letra em HD onde o quadro do jogo não tem letra) em todas as fotos do percurso: só a cena c3_6 tinha o defeito; refeita, zero.
- "ter" e "on." na moldura depois da fala c3_m217_04_022/023: erro nosso em `tools/ed5/insert.py` (`seguidas`), corrigido em `main`; não era do jogo nem da DLL.
- "Cash" azul-escuro na loja sem objeto de valor, e HP 0 em azul-escuro no painel: cores do próprio jogo, iguais com `hd_text=0`, em foto. Ficam como estão.
- Custo por quadro: não medido.

## 2.3 Histórico de falas
- Página "Dialogue" do menu do mod, da base. Fala nova: quando o jogo escreve um nome, ou quando a caixa recomeça sem nome.
- Visto em foto: morador com duas páginas, nome no meio da fala, narração sem nome, troca de falante.
- Explicação de item e texto de loja não entram; fala do vendedor (mesma janela 0x6B9820) entra. Lido no código, sem foto.

## 2.4 Salvamento rápido (`runtime/ed5/src/quick.cpp`)
- F5 grava, F9 carrega. Trocam-se na página "Controls". O jogo não usa F5; F9 só com a depuração dele ligada (seção 2.6).
- O jogo usa F10 no campo: pergunta se volta ao último ponto. F1 a F3 trocam o "Detail" do menu Other: Normal, Fair, Rough ([0x4D152C], 0x41D5A0).
- Arquivo: `ED5QUICK.DAT`, na pasta dos saves; o jogo nunca abre esse nome. "Suspend data" (`ED5SD200.DAT`) não é lido nem gravado.
- Conteúdo: os 0x7070 bytes de 0x6A6BD0, os mesmos do save do jogo, sem a cifra, e uma soma de 4 bytes. Tamanho e soma são conferidos antes de carregar.
- Momento seguro: a vez do jogador no campo (comando 1A do roteiro, 0x47C440, ponteiro em 0x4C02E0), parado numa casa. É onde o jogo abre o menu dele.
- Fora disso, em 500 ms: "You cannot save right now" ou "You cannot load right now".
- F9 sem arquivo: "No quick save yet". Arquivo que existe e não abre: "The quick save could not be read". Os dois em foto.
- Carregar: a mesma sequência do "Load" do jogo (0x415A3B a 0x415ACE), que recomeça o mapa com a exceção 0x4A0021.
- Gravação: arquivo `.tmp` novo, descarregado no disco, e só então a troca. Se falhar, o anterior fica.
- Conferido: save do menu e save rápido no mesmo lugar diferem em 6 bytes de 28784 (0x6A6C28, 0x6A6C48, 0x6A6C4C, 0x6A6F9C, 0x6A6FA4, 0x6A7BFC); 0x6A6FA4 é a vaga escolhida, os outros não foram identificados.
- Visto em foto ou no registro: gravar, andar, carregar; carregar depois de mudar de mapa; recusa em fala, loja, menu, batalha e título; byte trocado, a mais e a menos; gravação que falha; `ED5SD200.DAT` igual antes e depois de F5 e F9.

## 2.5 Linhas de execução
- Janela e desenho: a mesma linha, medido (número da linha em 0x456B20 igual ao da linha dona da janela, em duas partidas).

## 2.6 Opção "Debug" no menu do campo
- É do jogo original: 0x418034 e 0x455EA3 põem a 7ª linha quando o byte 0x4D692C não é zero.
- O exe só lê esse byte, nunca grava. Ele fica fora da área dos saves, então nenhum save liga a opção.
- Quem ligava: o passo `liga:d692c,1` de `tools/play.py`, usado pelo roteiro `ed5_camadas/c.sh`. Daí aparecer com um save e não com outro.
- Sem esse passo: 6 linhas, sem "Debug", em foto na vila e na caverna. A DLL não mexe no byte: na edição final a opção não aparece.

## 2.7 Acelerar (D4)
- Tab ou RB: segura ou liga/desliga, 2x ou 3x (página "Game"). De fábrica: segurar, 2x. Aviso "» 2x" no canto só enquanto o jogo acelera de verdade.
- O jogo não usa Tab no campo; Tab, Ins, Del, F6 a F8 e F11 só com a depuração ligada.
- O relógio que anda mais depressa é o `timeGetTime` (marca em 0x6BB5F4 a 0x6BB60C). Nenhum quadro de lógica é pulado.
- Decisão dela (D4): só em batalhas e falas, sem mexer em história, vídeo e música.
- Vale: batalha, e fala aberta no campo, na batalha ou em cena (`may_hurry` em `quick.cpp`).
- Não vale: cena sem fala, créditos, andar, menus, listas, escolhas, título, jogo de cartas, telas 4 e 8, nem enquanto toca música que não se repete (`performing`), porque o roteiro espera o fim dela (comando 1C).
- [0x6BB038] diz a tela: 0 título, 1 campo, 2 batalha, 3 cena, 4 e 8 final, 5 abertura, 6 cartas. [0x6BB03C]: 0x10 livre, 0x11 lista, 0x12 fala, 0xFF pergunta.
- RB segurado, em 2x, numa fala: 2,00x; solto: 1,01x.
- Cena presa à música, com 3x ligado: canto da Aria (capítulo 8), audição em Rytom (capítulo 2) e recital de Pinsel (prólogo) seguem a música. Medido antes de a cena sem fala voltar a 1x; hoje só a fala aberta acelera nelas.
- Por isso as músicas de ressonância na batalha tocam em 1x mesmo com a tecla ligada.
- Medido pelo relógio do jogo, em 3x ligado, amostra a cada 20 ms: fala 3,00x (51,6 s), batalha 3,01x (50,1 s), campo e cena sem fala 1,00x (41,8 s), lista 1,00x.
- A lógica também acompanha (`wait_from` em `quick.cpp`): o jogo contava cada espera a partir de quando a pedia e perdia o atraso da anterior. Com a tecla ligada, a espera conta do fim da outra. Em 1x nada muda.
- Passos da lógica por segundo na batalha ([0x6A6C48], mediana de janelas de 0,5 s): 1x 59; 2x de 110 para 117; 3x de 164 para 176.
- Letras da fala, em pontos por segundo ([0x6B9890], amostra de 20 ms, medida grosseira): 1x 400; 2x de 672 para 926; 3x de 741 para 1361.
- Medido escondido, a 1280x960, com outras tarefas no PC. Em 4K e com filtros: não medido.
- Música: usa outro relógio (`timeSetEvent`, 0x404AC0), lido no executável.
- Música medida em 2026-12-24, numa batalha, com 3x: com o botão, relógio do jogo 3,00x e música 1,0000x (60 s); sem ele, 1,0001x (78 s). Medida: o trecho que toca no DirectSound, achado no WAV, contra o relógio real; frequência não muda. Música em MIDI (opção do jogo) não medida; ninguém ouviu. Medidor: `work/guardado/musica`.

## 2.8 Salvamento automático (D9)
- Ao chegar a outro mapa, na primeira vez do jogador (0x480BF7 marca a chegada).
- Arquivos: `GAGAUTO1.DAT` a `GAGAUTO5.DAT`, na pasta dos saves, em rodízio. O jogo nunca abre esses nomes.
- Conteúdo: o mesmo do salvamento rápido, com lugar, data e foto.
- Página "Saves": liga, desliga e carrega (Enter duas vezes), nas mesmas condições do F9.

## 2.9 Foto (D12)
- F12: a imagem como está. F8: só o mapa e os personagens (1296x792 em tela de 1080 linhas).
- Pasta: `Imagens\The Legend of Heroes V`. Nos testes: `photos` ao lado do jogo.
- Sem interface: a DLL guarda o mapa com personagens antes das janelas, dos nomes e dos números (`keep_whole` em `layers.cpp`).
- Visto em foto: campo, fala, menu, loja e batalha, sem janela e sem ponteiro.
- Tela inteira sem mapa (título, abertura): F8 fotografa a tela toda e tira só o ponteiro (`take_pointer_out` em `layers.cpp`). O jogo guarda o que está debaixo do ponteiro (0x465C10).
- O ponteiro só é tirado se o desenho dele estiver mesmo na tela, ponto a ponto. Visto em foto: título com ponteiro, abertura sem ponteiro.

## 2.10 Tema do menu (D5, `runtime/ed5/src/theme.cpp`)
- Moldura: [0x4D62AC], 48x48 pontos. Ponteiro: a mão nº 8 de [0x4D6570]. Cores: a paleta do jogo.
- Tudo é lido da memória do jogo; nada dele está no repositório.
- Fonte Palatino Linotype.

## 2.11 Perfis (D10)
- Vêm da base: Original, Recommended, Maximum (`docs/modernizacao_ed3.md`, seção 2.10).

## 2.12 Movimento suave (B5, `runtime/ed5/src/motion.cpp`)
- Feito em 2026-12-23. "Smooth motion" na página "Game" do menu do mod. Ligado nos perfis Recommended e Maximum e, desde 2026-12-23, de fábrica.
- O jogo dá um passo a cada 17 ms e desenha todos. Quem anda vai 2 pontos por passo (mouse perto do Forte) ou 4 (teclado: corre).
- Com o item, cada passo de 2 pontos ou mais ganha uma imagem no meio: 58 imagens por segundo passam a 115. Quem anda 1 ponto por passo (parte da batalha e das cenas) não tem meio e fica igual.
- Como: em 0x4246FE a DLL põe câmera, camada 2 e pessoas no meio do caminho, chama o desenho do próprio jogo, mostra (0x49B4A0), repõe os valores e só então deixa sair o desenho normal. Lógica e ritmo não mudam.
- Medido, casa de 16 pontos: andando, 135,5 a 137,6 ms com o item e 135,9 a 138,1 sem; correndo, 68,2 a 68,7 com e 68,2 a 68,5 sem. Igual com Recommended e Maximum em 3840x2160.
- Quatro imagens por passo não cabem: mostrar cada uma custa cerca de 2 ms, o passo seguinte começa atrasado e o jogo pula o desenho dele (de 25% a 50% dos passos, medido).
- Com uma no meio, o jogo ainda pula de 0 a 3% dos desenhos, com outros trabalhos rodando na máquina. A posição continua certa.
- Prova: rajadas de 400 imagens seguidas da tela do jogo. Cada imagem é a anterior deslocada pelo que a câmera andou; só diferem os pontos das pessoas e do mar, nada na borda nem na interface.
- A conta (ritmo e posição do meio) fica em `runtime/ed5/src/half_way.h`, sem o jogo.
- Fica sem imagem no meio: troca de mapa, pulo de mais de 8 pontos, tremor, clima, efeito de batalha, fala aberta (o mapa não anda) e Tab na batalha (já são 176 passos por segundo).
- Tremor ([0x6A6C2C] e [0x6A6C6C]), visto em 2026-12-23 na vila 148, por atalho, e no navio (mapa 12), que balança sozinho: 299 passos seguidos sem imagem no meio. No navio o item não muda nada.
- Magia, vista na luta do Octo Mage (mapa 272): 1955 passos com efeito e nenhuma imagem no meio; passo de 17,1 ms (mediana) com e sem o item.
- Troca de mapa andando, do 112 para o 117: a câmera salta 576 pontos e não há imagem no meio.
- Não visto: clima ([0x4D52C0]), os atalhos não o ligaram; só lido no código. Escada dentro do mesmo mapa, os atalhos não chegaram a ela; usa o mesmo comando 14 da troca de mapa.
- A poeira do mapa 112 e as segundas camadas tipos 8, 9, 0xB e 0xD não avançam no desenho, e sim no roteiro: o item não as acelera (lido no código).
- A luz da tocha (camada 2 tipo 2, [0x6A6C20]) treme 0 ou 2 pontos ao acaso e não entra na conta: no meio, a trama dela mudava de brilho.
- Defeito achado e consertado: na saída da vila a posição continua de um mapa para o outro, mas a parte do mapa na memória muda ([0x4D6898], [0x6A6BFC], [0x6A6C00]); a câmera no meio lia fora dela e o jogo caía em 0x420575.
- Limite: só com a opção do jogo que copia a imagem para a tela ([0x4D1530] = 1), ligada de fábrica (fica na tela do "Detail", lido no código). Desligada, o item não faz nada: não testado.
- Seguidor ([0x69F408], comando 4B): o cão do Jan andando atrás do Forte na vila 148, em rajada: ele e o mapa seguem certos nas imagens do meio.
- "Detail" do menu Other ([0x4D152C]): Fair e Rough só pulam desenhos (0x424669). Em Normal não pula.

## 2.13 Percurso em inglês
- Saltos pelo menu de teste do próprio jogo (mapa 152), em cópia com o roteiro trocado. Prova de tela, não de jogo contínuo.
- Vistos: falas e mapas dos capítulos 1 a 8, fim do capítulo 4, final inteiro até "Fin" e a conversa depois dele.
- Batalhas vistas, pelos atalhos de teste: Poison Bug e Dug/Jiri/Zab (prólogo), Dealer/Boss e Swing Gang (1), Mist Eye e Mad Eye (2), Nue (3), Numeros 214 (4), Mirage 123 (5), Armed 237 (6), Nove/Zwell/Quat (7) e Dogma, o chefe final (8). O capítulo de cada mapa vem da lista de pontos de teste do jogo; nos mapas 214 e 237 é dedução pelo número.
- Pirate Ramon (76), Numeros (114) e Fang/Umbrella (142) travavam só pelo atalho. Pelo gatilho do roteiro, no mapa e com o grupo do ponto de teste daquele capítulo, não travam: derrota com o grupo do jogo, e vitória com o mesmo grupo no nível 50, com a cena depois dela e a volta a andar.
- Causa: a luta usa como inimigos os personagens do mapa, e é a cena que os põe no lugar. Sem a cena eles ficam em (0,0), fora da janela de 37x23 casas do achador de caminho (0x4085C0), que não confere o limite e não acaba (0x4086BC a 0x408701).
- No mapa 76 são duas lutas: Pirate (1e 02) e o próprio Ramon com Breger (1e 0c), jogadas em sequência, sem atalho entre elas: primeira vitória, cena com Slade, andar até a escada, segunda vitória, cenas até o navio fugir.
- Pular para a segunda (marcando 0x6DE à mão) trava quando alguém mira o Breger: a cena pulada (0x693 a 0x6AB) é a que o põe ao lado do Ramon; sem ela ele fica 18 linhas abaixo, fora da janela. Na ordem do jogo ele está em (2949,5570), no lugar.
- Sem a DLL não foi rodado: o jogo original mudaria a resolução da tela dela. O roteiro foi lido nos arquivos.
- As outras 37 lutas da lista não foram vistas. Soldier (129) não abre pelo atalho.
- Mapa 148: os 5 cães iguais em fila são do jogo (personagens 15 a 19, mesmos dados no original em japonês). O mapa sai igual ponto a ponto com `hd_text=1` e `0`.
- Mapa 148, faixas marrons ao lado dos muros, quadrados creme e pedaços laranja: são do jogo original. O mapa desenhado sem o jogo, só com os arquivos japoneses, tem os mesmos no mesmo lugar (`docs/fotos_teste/ed5_5.png`).
- Não são sobra do teleporte: esse desenho usa só as peças do próprio 148. Nenhum comando 14 leva ao 148; chegar por porta não foi testado.
- Arquivos de mapa comparados com os originais em 2026-12-23, sem abrir o jogo: DT04, DT05 e DT06 iguais byte a byte; DT01 igual em 393 de 400 entradas, e nas outras 7 só mudam as peças das placas traduzidas.
- DT00: cabeçalho de peças, ligações, personagens e gatilhos iguais nos 284 mapas que `load_map` lê. A sequência de comandos não foi comparada.
- Descanso: visto inteiro no mapa 18 (cama do Dorso), pelo gatilho do roteiro: pergunta, "Yes", tela escurece, acorda, fala. HP já estava cheio: a cura não foi provada.
- O que antes se chamou aqui de "cena de dormir" (comandos 57 a 59, mapas 1, 2, 18, 98 e 325) é a apresentação de música, não hospedagem.
- Hospedagem paga, com hospedeiro: nenhuma achada na busca por palavras do texto e pelo comando 8C (descanso); a busca não prova que não existe.
- Títulos dos capítulos 1 a 7 e do final, fins de capítulo, placas e nomes de música: vistos.
- Atalhos e como abrir cada um: `work/guardado/runtime/ed5_texto/saves_imagens/LEIA.txt`.
- As falas que passavam da janela no mapa 217 eram do erro do `insert.py` acima; corrigido em `main` (9 falas). Não refeitas em foto neste branch.
- Japonês que sobra, sempre imagem: logotipo e título de capítulo (menu e abertura), texto da abertura, narração de fim de capítulo e do final, nome da música no palco, nomes nos créditos, ícones de ação da batalha.
- O salto "Lect Island after the collapse" trava em 0x421F3D, também na DLL anterior ao texto em HD. A mesma cena, vinda do ponto anterior, passa: é do atalho.
- Fim do jogo pelo menu Other, Quit: o processo sai com código 13, igual na DLL anterior.

## 2.14 Controle, mouse, som e pasta com acento
- Controle simulado: título, fala, menus, loja com compra, batalha, andar e menu do mod. O B que fecha o menu do mod não chega mais ao jogo, nem segurado (conserto da base, 25dd1af; visto em foto).
- Mouse no menu do mod: abas, setas, X e a roda na página "Dialogue".
- Som: `.music` em `runtime/ed5/src/game.cpp`; música = buffer sem DSBCAPS_STATIC (423360 bytes, marcas 0x100E0).
- Medido no nível de saída do Windows, com o jogo mudo: música em 30% dá um terço do nível de 100%; em 0, zero; sem foco, zero; com foco, volta.
- Volume de efeitos e música em MIDI: não medidos.
- Pastas `Coleção\ED5` e `José`, com `DISC\` dentro: título, carga, F5, F9, foto e menu, sem mudança no código.
- `gagharv_crash.log`: da base (`runtime/common/runtime_util.h`), ligado nos três jogos, com autoteste. A queda da partida anterior é guardada quando o jogo abre de novo.
- `gagharv_runtime.log`: "Map N, entry N" a cada chegada a um mapa, antes de ele ser montado (0x480BF7; número em 0x6A6C40, entrada em 0x6A6C44). Visto em saltos e andando, do 112 para o 117. Andar dentro da mesma estrada não troca de número.

## 3. Plano da fase 2
- 1º: separar mapa, sprites e interface (A12): feito em 2026-12-22.
- 2º: salvamento rápido (D3): feito em 2026-12-23.
- 3º: texto em HD (A7, D7, D8): feito em 2026-12-23; de fábrica desligado, decisão dela.
- 4º: acelerar, automático, foto e tema (D4, D9, D12, D5): feito em 2026-12-23; falta ela aprovar o tema.
- 5º: mais cenário nas laterais (A4): o item mais difícil deste jogo.
- Tela larga: a janela de 576 px pode crescer, porque o mapa de origem tem 320 blocos (2560 px); falta provar que o motor aceita outro tamanho.
- A moldura e o painel de baixo têm de ser reposicionados.
- Por último: controle real e manual.

## 4. Régua (`C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`)
| item | estado | prova ou motivo | dificuldade |
|---|---|---|---|
| A1 | sim | imagem inteira e sem esticar, em foto, em 640x480, 1024x768, 1280x720, 1920x1200, 1920x1080, 2560x1080, 2560x1440, 3840x1080 e 3840x2160 (simuladas) | baixa |
| A2 | não provado | código vem da base (`game_window.h`: DPI, sem borda, Alt+Enter, segundo monitor); não aberto em janela visível | baixa |
| A3 | não provado | menu do mod muda janela e tela cheia com o jogo aberto; não fotografado | baixa |
| A4 | não | medido: nada além da janela de 576x352; o mapa de origem tem 2560 px, então há cenário para mostrar, mas a janela e a moldura precisam mudar | alta |
| A5 | sim | preto de fábrica; desfoque visto em foto | baixa |
| A6 | sim | fotos com e sem filtro em 1920x1080, 2560x1440 e 3840x2160 (simuladas), em vila, loja e batalha: só cenário e interface mudam, 0 pontos de sprite alterados; FSR 1 de fábrica nos dois | alta |
| A7 | sim, como opção: ela escolheu a letra original de fábrica, 2026-12-23 | letra na resolução da tela, vista de 640x480 a 3840x2160 (simuladas); três fontes em `docs/fotos_fonte/ed5/`; limites na seção 2.2 | média |
| A8 | não provado | a imagem inteira cresce com a tela, então a interface não encolhe; conferir quando houver tela larga | baixa |
| A10 | sim | brilho e gama vistos em foto | baixa |
| A11 | sim | CRT com o mesmo desenho em 1080, 1440 e 2160 linhas, em foto | baixa |
| A12 | sim | camadas vistas em foto: vila, casa, estrada, caverna, navio, fala, menus, equipamento, itens, gravar, loja e batalha; seção 2.1; não vistos: magias, mapa de rota, mapas de meio e fim de jogo | alta |
| A13 | não provado, falta monitor HDR | "HDR output" e "White of the game in HDR" (80 a 480 nits, de fábrica 200), na página "Colors"; desligada de fábrica e só oferecida com o HDR do Windows ligado no monitor da janela. Autoteste: preto, branco, cinza e milhares de pontos com a luz certa (erro abaixo de 0,5%); sem HDR ou desligada, nenhum ponto muda; a foto é sempre a mesma. Da base, vista só no ed3. A imagem em HDR não foi vista | média |
| A14 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A15 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A16 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A17 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A18 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| A19 | falta ela testar | título, mapa, batalha e abertura, em foto; `docs/PLANO.md`, "Moldura nas laterais" | média |
| A20 | não | zoom do mapa não feito | média |
| A21 | não | depende de amostra aprovada por ela | média |
| A22 | não provado | predefinições do CRT prontas na base; sem foto neste jogo | baixa |
| B1 | não provado, aguarda OK dela | - | média |
| B2 | não provado, aguarda OK dela | - | média |
| B3 | não provado, aguarda OK dela | - | baixa |
| B4 | não provado, aguarda OK dela | - | baixa |
| B5 | feito 2026-12-23 | uma imagem no meio de cada passo: 115 por segundo andando, casa no mesmo tempo; seção 2.12 | alta |
| B6 | não provado, aguarda OK dela | - | média |
| C1 | não provado | Xbox por XInput e controles da Sony por mensagens da janela, da base; não ligado neste jogo com controle real | baixa |
| C2 | não provado | controle simulado em todas as telas da seção 2.14; falta um controle de verdade | média |
| C3 | não provado | da base; sem teste neste jogo | baixa |
| C4 | não provado | menu de remapear da base ligado às teclas deste jogo; sem teste | baixa |
| C5 | não | o jogo não mostra botões do controle | média |
| C6 | não provado | zona morta e velocidade do ponteiro no menu; o jogo não usa vibração | baixa |
| C7 | não se aplica | motor 2D: não há cena 3D (só DirectDraw, medido nos imports) | - |
| D1 | sim | menu em inglês, com teclado, controle e mouse; seção 2.14 | baixa |
| D2 | sim | arquivo com lixo e arquivo cortado: o jogo abre e o menu funciona, em foto | baixa |
| D3 | sim | F5 e F9, arquivo separado, só no campo; igual ao save do jogo fora de 6 bytes; falha e arquivo estragado vistos; seção 2.4 | alta |
| D4 | sim | fala 3,00x, batalha 3,01x; cena sem fala, andar e listas 1,00x; música medida: não acelera; seção 2.7 | média |
| D5 | não provado, falta a aprovação dela | moldura, ponteiro e cores do jogo, vistos nas 9 telas de A1; seção 2.10 | média |
| D6 | não provado | Home abre o menu; F1 não, porque o jogo a usa para "Detail: Normal" (seção 2.4) | baixa |
| D7 | sim | página "Dialogue" com conversa longa, rolada até o começo e de volta, em foto, e com a roda do mouse | média |
| D8 | não, a letra maior não refaz linhas nem páginas | 80% e 110% em 30 falas, nada cortado nem fora da caixa, em foto; velocidade do texto é a do menu System do jogo. Hoje a quebra vem pronta de `tools/ed5/insert.py`, em colunas de 8 pontos; em 110% a DLL estreita a letra para caber (3472 de 46750 linhas de fala, até 76% da largura), sem sair da caixa pelo cálculo. Caminho medido em 2026-12-23: quebrar nas ferramentas já pela largura da letra em 110%; 198 páginas pediriam uma página a mais | alta |
| D9 | sim | grava ao mudar de mapa e carrega pela página "Saves", em foto; seção 2.8 | alta |
| D10 | sim | Original, Recommended e Maximum, da base; de fábrica Maximum, decisão dela, 2026-12-23 | baixa |
| D11 | sim | volume de música e silêncio fora da janela medidos; volume de efeitos ligado, não medido; seção 2.14 | média |
| D12 | sim | com e sem interface, em campo, fala, menu, loja e batalha; seção 2.9 | média |
| E1 | não provado | a base recria o vídeo quando o dispositivo se perde; sem teste neste jogo | média |
| E2 | não provado | só há Windows 11 e uma placa neste PC | - |
| E3 | sim | `Coleção\` e `José\` com `DISC\` dentro (seção 2.14); letra fora da página de código do Windows não testada | média |
| E4 | sim | 3 encerramentos forçados durante F5 seguidos: `ED5QUICK.DAT` inteiro em todos; saves reais dela não usados | média |
| E5 | sim | X da janela e Alt+F4: código 0; Quit do menu do jogo fecha sem falha no registro, com o código 13 do próprio jogo | baixa |
| E6 | não provado | registro em `gagharv_runtime.log` e caixas de aviso da base (queda, exe desconhecido, Direct3D que não abre, pasta sem escrita), provocadas só no ed3; aqui, falha não provocada | baixa |
| E7 | não provado | não testado pela Steam | baixa |
| F1 | não provado | abertura, falas, menus, itens, livros, loja, batalha em todos os capítulos, chefe final, derrota e final vistos; falta jogo contínuo; seção 2.13 | média |
| F2 | não provado | 8 capítulos vistos por salto de teste, sem saves reais de meio e fim; seção 2.13 | média |
| F3 | não provado | abertura e final tocam inteiros; os textos deles ainda são imagem em japonês | alta |
| G1 | não provado | instalador é de outra etapa (`tools/install.py`, de outro agente) | média |
| G2 | não provado | a DLL confere os bytes do exe antes de mexer; exe diferente não testado | baixa |
| G3 | não | manual não escrito | baixa |
