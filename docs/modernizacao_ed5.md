# Modernização: ed5 (V, Cagesong of the Ocean)
Estado (2026-12-23): fase 1 feita; da fase 2, feitos: camadas e filtros por camada (A6, A12), texto em HD (A7, D8), histórico de falas (D7), salvamento rápido e automático (D3, D9), acelerar (D4), tema do menu (D5), foto (D12) e perfis (D10). A DLL abre o jogo sem o DVD na unidade, escondido e mudo, e chega à primeira fala. O exe não muda no disco.
Próximo passo: ela escolher a fonte por `docs/fotos_fonte/ed5/`, aprovar o tema do menu e o filtro do perfil Recommended; depois a ordem da seção 3. B1 a B4, B6 e janela visível: só com OK dela.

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
- Fala com item no meio, escolha e legenda: vistas com roteiro de teste (`work/tmp/runtime/ed5_texto/fala.py` e `fala2.py`).
- Tamanhos vistos: 1920x1080, 2560x1440 e 3840x2160 (simulados), com e sem filtros.
- `hd_text=0`: 11 telas comparadas com a DLL anterior em 1920x1080; nenhum ponto diferente fora dos que o próprio jogo mudou (água, moradores).
- Continuam na letra original: números de dano (são imagem), setas e ícones, letras japonesas, narração da abertura (é imagem), título de capítulo no menu (é imagem).
- Limite: letra de uma fala coberta por outra janela, com texto novo por cima, aparece na letra original. Visto só com roteiro de teste; nos do jogo a escolha abre longe da fala.
- Cor: o degradê de 16 linhas do jogo (tabelas 0x4BFA3C, 0x4BFA7C, 0x4BFABC), por `hd::Ramp`.
- Fala e painel comparados com as amostras em `docs/fotos_fonte/ed5/`: só diferem os pontos que o próprio jogo mexe.
- Rótulos "LV.", "HP." e "MP." do painel: imagem no jogo (0x4970A0), escritos por cima em HD (`draw_labels`).
- "----" sai com os traços separados: o hífen de Palatino não encosta.
- Não vistos em HD: lista de magias e pedras cheias, subida de nível, vitória, caderno de monstros, passos do meio da legenda que surge.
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
- Tab ou RB: segura ou liga/desliga, 2x ou 3x (página "Game"). De fábrica: segurar, 2x. Aviso "» 2x" no canto, só quando vale.
- O jogo não usa Tab no campo; Tab, Ins, Del, F6 a F8 e F11 só com a depuração ligada.
- O relógio que anda mais depressa é o `timeGetTime` (marca em 0x6BB5F4 a 0x6BB60C). Nenhum quadro de lógica é pulado.
- Vale: batalha, fala e cena. Não vale: andar, menus, listas, escolhas, título, jogo de cartas e final (`may_hurry` em `quick.cpp`).
- [0x6BB038] diz a tela: 0 título, 1 campo, 2 batalha, 3 cena, 4 e 8 final, 5 abertura, 6 cartas. [0x6BB03C]: 0x10 livre, 0x11 lista, 0x12 fala, 0xFF pergunta.
- Medido pelo relógio do jogo: fala 3,00x; batalha 3,08x; parado, andando, menu, loja e sem Tab 1,00x.
- Música: usa outro relógio (`timeSetEvent`, 0x404AC0), lido no executável. Não ouvida.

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
- Fora do campo e da batalha, F8 não tem mapa para mostrar.

## 2.10 Tema do menu (D5, `runtime/ed5/src/theme.cpp`)
- Moldura: [0x4D62AC], 48x48 pontos. Ponteiro: a mão nº 8 de [0x4D6570]. Cores: a paleta do jogo.
- Tudo é lido da memória do jogo; nada dele está no repositório.
- Fonte Palatino Linotype.

## 2.11 Perfis (D10)
- Vêm da base: Original, Recommended, Light (`docs/modernizacao_ed3.md`, seção 2.10).

## 3. Plano da fase 2
- 1º: separar mapa, sprites e interface (A12): feito em 2026-12-22.
- 2º: salvamento rápido (D3): feito em 2026-12-23.
- 3º: texto em HD (A7, D7, D8): feito em 2026-12-23; falta ela aprovar a fonte.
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
| A7 | não provado, falta a escolha da fonte por ela | letra na resolução da tela, vista em 1920x1080, 2560x1440 e 3840x2160 (simuladas); três fontes em `docs/fotos_fonte/ed5/`; limites na seção 2.2 | média |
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
| D3 | sim | F5 e F9, arquivo separado, só no campo; igual ao save do jogo fora de 6 bytes; falha e arquivo estragado vistos; seção 2.4 | alta |
| D4 | não | trava em 0x498F80 (n x 16 ms) achada; falta acelerar só batalha e fala | média |
| D5 | não | falta o tema com as figuras do jogo (`menu_theme.h`) | média |
| D6 | não provado | Home reservada para o menu; F1 apertada no campo, sem efeito visível em foto; o jogo a usa para "Detail: Normal" (seção 2.4) | baixa |
| D7 | não provado | página "Dialogue" vista em 1920x1080 com falas, nome no meio e narração; rolagem, roda do mouse e controle sem teste neste jogo | média |
| D8 | não provado | tamanho de 80% a 110% no menu, da base, sem foto neste jogo; velocidade do texto é a do menu System do jogo | alta |
| D9 | não | o D3, de que ele depende, está pronto | alta |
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
