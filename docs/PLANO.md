# Plano: trilogia Gagharv (ED3, ED4, ED5), japonês e modernização
Estado (2026-12-24): texto dos três jogos 100% traduzido e inserido; movimento suave, HDR, letra em alta resolução, pinturas em alta e instalador em `main`, compilados e com autoteste ok. Três revisões corrigidas. Percurso por saves montados e atalhos, não em partida corrida. Repositório privado: `maliquem/Gagharv-Trilogy-Project`, enviado com o OK dela em 2026-12-24.
Entrega de 2026-12-24 em `D:/Jogos Modernizados/<título em inglês>/`, uma pasta por jogo: `Mod` (instalador, manuais) e `Jogo completo` (3,7 a 3,8 GB, com o mod e as pinturas em alta). Conferido: somas, `/verify`, abrir sem DVD, título, mapa, F5, andar e F9 nos três. Instalador trocado em 2026-12-26, com todas as pinturas do Gemini: 78 MB, sha256 af1525f2.
Próximo passo: 1) ela testar o `Jogo completo` e dizer o que mudar; 2) decisões da linha seguinte; 3) medir desempenho e abrir janela visível, com o OK dela. Limpeza de 2026-12-24 com o OK dela, em duas vezes: 9,5 GB e depois 19 GB (`work/discs`, `work/game`, `work/teste`, `work/tmp/instalador`). Voltam a partir de `Jogos/`: `docs/RETOMADA.md`, seção 2.1. Saves e roteiros de teste em `work/guardado` (`saves_teste`: os que estavam em `work/teste`).
Decisões dela a pedir com a build: cores escuras do original nos menus; taxas fixas do movimento suave (III 125, IV 240, V 115 imagens/s); tema do menu; andar do III em 64 ms por casa; pular a abertura do III (7 min 29 s, o original não pula); itens da régua não feitos: A4 (IV e V), A19, A20, A21 (nenhum retrato visto nas falas dos três). Falta sem dono: movimento suave do ed4 com o PC livre; controle real, som ouvido, monitor HDR e DVD real.
Quedas do ed4: a de 23/12 tem causa e conserto (entrada de mapa inexistente, só por atalho de teste; `docs/modernizacao_ed4.md`). As duas de 22/12 continuam sem causa provada.

## 1. Pedido dela (literal, 2026-12-22)
- "Traduzir e modernizar os 3 jogos da trilogia. Fazer simultaneamente, mas como se passam no mesmo mundo, tome os devidos cuidados."

## 2. Jogos
| slug | jogo | ano no mundo | executável | texto sem repetição (medido, busca aproximada) |
|---|---|---|---|---|
| ed3 | 白き魔女 (2007, motor DirectDraw) | 992 | `Ed3_win.exe` | 539 mil letras |
| ed4 | 朱紅い雫 (2007, DirectDraw em DLLs) | 936 | `ED4_XP.EXE` | 630 mil letras |
| ed5 | 海の檻歌 (2007, motor DirectDraw) | 943 | `Ed5_xp.exe` | 607 mil letras |
- `Jogos/` é original: só leitura.

## 3. Cuidados do mundo comum
- Ordem no mundo: ed4 (936), ed5 (943), ed3 (992). Ordem de lançamento: ed3, ed4, ed5. Cronologia oficial da Falcom: créditos do ed4, copiada em `docs/leitura/cronologia.md`, seção 1.
- Nome, lugar, magia, deus, moeda, calendário e frase que aparecem em mais de um jogo têm um inglês só: `traducao/serie/nomes.tsv`. Só a sessão principal edita.
- As três extrações terminam antes de fechar essa tabela. Nenhum lote começa antes dela.
- Segredo revelado em um jogo não pode vazar em outro. Caso conhecido: ラップじいさん (ed3) e Michel (ed4, ed5); o ed3 revela em `c3_086_ev01_027`.
- Grafias latinas da própria Falcom: mapas `work/img/ed3/DT15_0009.png` e ed4 `SYSTEM` 6. São a primeira referência de lugares.
- Frase, canção, poema ou lenda citada em outro jogo: `callbacks` com `cross_game_echo` na Bíblia, texto único.

## 4. Decisões dela
- Todas de 2026-12-22.
- Idioma: só inglês, direto do japonês.
- Nomes: grafia própria e fiel ao japonês, uma tabela única para a trilogia; forma correta do nome real quando reconhecível. O da Bandai só fica quando já é o certo (Avin, Michel, Thomas, Gagharv).
- Laterais: preto liso de fábrica; imagem desfocada como opção (A5). Pedido mais novo dela, 2026-12-24: moldura com arte do jogo (seção "Moldura nas laterais").
- Salvamento e carregamento rápidos por botão, mais automático ao trocar de área, em arquivos separados (D3).
- Acelerar batalhas e falas 2x ou 3x segurando um botão, sem mexer em história, vídeo e música (D4).
- Jogar sem o DVD: os dados do disco são lidos de uma pasta no HD, tirada do ISO dela. O patch não leva dados do jogo.
- Estilo dos três: natural, com narração de livro de histórias (`traducao/serie/estilo.json`).
- Títulos: III "The White Witch", IV "A Tear of Vermilion", V "Cagesong of the Ocean".
- Piadas e pontos de gosto das Bíblias do ed3 e do ed4: seguir a recomendação (campo `aprovado` em `duvidas`); mesmo critério no ed5: piada nova quando a literal perde a graça, sem insulto, conta errada do original corrigida.
- Lotes: os três jogos juntos, no máximo 6 agentes por vez, cerca de 98 lotes (estimativa de 25 a 35 milhões de tokens); começam quando o teste nos jogos passar.
- Títulos de capítulo do ed3 no painel: 12 letras por linha, então saem encurtados (`x_capitulos`). Ficam assim, porque a letra de fábrica é a original.
- 2026-12-23: letra ORIGINAL do jogo em falas e menus, de fábrica (texto em alta resolução continua como opção, desligado, com Sitka Text); logotipo A; título do IV sem o eco; perfil de imagem de fábrica: Maximum. Narrações desenhadas em Palatino (não havia letra original em inglês para elas).
- Testes: cópias abertas em janela escondida e muda, pela fila, mesmo com ela no PC. Medir desempenho ou abrir janela visível: perguntar antes.

## 5. Medido
- `LB DAT`: contêiner igual nos três. `tools/lbdat.py teste`: todas as entradas comprimidas de roteiro, mapa e imagem abrem.
- ed3 e ed5: hiragana em meia largura, katakana entre `｢` e `｣` (`tools/falcom_text.py`). ed4: CP932 direto.
- ed3 `0x438C90`: avaliador de expressões do roteiro (memória de 8 KB em `0x4C43AC`).
- `ED3_DT22.DAT`, `PICTURE.DAT`, `ED5_DT11.DAT` (2,3 a 2,7 GB): lidos do DVD na abertura; o instalador não os copia. Função do ed3: `0x438840`.
- ed5 `DT07`, `DT08`, `DT10`: abertura, final e logotipo em `.mmv` e bitmaps, com índice de nome, tamanho e posição.
- ed4: vídeo e entrada em `DLLDV\*.DLL` (WIN565, FULL565...), carregadas pelo exe. Fontes em bitmap de 12, 14, 16, 24 e 32 pontos.

## 6. Mapa
- `tools/lbdat.py`: abre, confere e regrava pacotes. `tools/install.py`: monta `work/game/<slug>`.
- `docs/leitura/nomes_oficiais.tsv`: grafias da Bandai (PSP) e outras, com fonte. Pista, não regra.
- `work/discs/<slug>`: disco aberto. `work/game/<slug>`: cópia instalada. As duas apagadas em 2026-12-24; refazer: `docs/RETOMADA.md`, seção 2.1. `work/raw/<slug>`: entradas já descomprimidas.
- Base da modernização: `C:\src\The War on Genesis Project\runtime\common` (só leitura; copiar). Régua: `C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`.
- Base da tradução por lotes: `C:\src\The War on Genesis Project\tools\lote.py` e `docs/PEDIDO_TRADUCAO.md`.

## Arte 2D ampliada (Nano Banana 3)
- Pedido dela, repassado pela sessão coordenadora `local_249e1350-6b1b-4c9d-90b8-005e449d4fb8` (2026-12-22): juntar a arte 2D para ela ampliar.
- Entregue: `C:\src\Arte 2D para upscale\Legend of Heroes III|IV|V` (130, 113 e 223 imagens, com `indice.tsv`). Grades, envio e aprovação ficam com a coordenadora.
- Fora do primeiro lote: imagens com `texto=original` (163), `DT14_0014_p02` do ed3 (paleta duvidosa), ícones 16x16 e 24x24, rostinhos 32x32 do ed4.
- Cena 16:9 volta com a arte original no centro, na mesma escala.
- Só ampliar, sem laterais: ed3 `DT13_0876` e `DT13_0275`. Esperando o logo em inglês: ed5 `DT07_sc03_bg2`.
- Falta decisão dela (a coordenadora pergunta): cena 16:9 no lugar das laterais pretas nessas telas. Até lá valem as laterais pretas. Situação em 2026-12-25: `docs/arte_ampliada.md`, seção 1.
- Feito (2026-12-24): 110 pinturas em alta nos jogos, com o inglês escrito por cima, e opção "Paintings" no menu. Como funciona e como acrescentar as do Gemini: `docs/arte_ampliada.md`.
- Falta: achar a paleta certa de `DT14_0014_p02` vendo a cena no jogo.

## Cenário e interface em 2x (Colab)
- Decisão dela, repassada pela coordenadora (2026-12-22): arte desenhada vai no Gemini; interface, cenário e o resto em 2x pelo Colab; sprites nunca. Formato: `C:\src\Texturas para upscale 2x\FORMATO.md`.
- `interface` e `icones` já entregues: a coordenadora separa.
- Cenário (tiles) em 2x: hoje não, nos três. A DLL recebe o quadro de 640x480 com cenário, sprites e interface misturados.
- Depende do A12 (separar camadas). ed3 parece viável (0x42DF90); ed4 e ed5 sem a ordem dos sprites mapeada. Paleta das peças do ed3 não descoberta.
- Hipótese: ampliar mapas montados, não peças soltas, para evitar emenda entre blocos.
- Palavras dela, repassadas (2026-12-22): "acho que os legends of hero são todos de pixel art".
- Decisão dela, repassada (2026-12-22), "Mandar pro Gemini": pinturas da abertura e do final do ed3 e do ed5 vão no Gemini. A coordenadora gera, ela aprova o antes e depois, e só então recolocamos no jogo.
- Cenário, sprites e ícones dos três ficam em pixel, sem 2x. A coordenadora disse isso a ela na mesma pergunta, e ela não pediu mudança.
- Não montar pacote de cenário. O A12 continua na fila por causa dos filtros.

## Moldura nas laterais (A19): arte pronta, falta ela aprovar e pôr nos jogos
- Pedido dela, 2026-12-27: "Coloque o NB3 para fazer o outpainting das molduras que os jogos já tem". Vale no lugar das ideias da tabela abaixo.
- Pedidos dela, 2026-12-27: "faça o upscale com outpainting" (o miolo tinha ficado em baixa resolução) e refazer a do muro com lírios ("da pra perceber o outpainting"). Feitos.
- Feito: `tools/moldura.py` redesenha a moldura inteira em alta (miolo e lados juntos, no Nano Banana 3) e amplia no JaNai. Seis artes de 3840x2160 em `work/molduras/<nome>.png` (o 4:3 do jogo ocupa 2880 pontos a partir do 480): `ed3_mapa` (`DT15_0000`), `ed4_mapa` (`SYSTEM_0000`), `ed5_mapa` (`DT09_0017`), `ed5_titulo` (`DT09_0016`), `ed5_abertura1` e `ed5_abertura2` (`DT07_s1_frm_m`, `DT07_s2_frm_m`).
- Medido: miolo sem desvio de posição contra o original nas seis; cor até 12 de 255 de diferença, sombras mais fechadas. Recusadas em `work/molduras/recusadas/`.
- Antes e depois: `work/entrega/molduras_mapa.jpg` e `molduras_V.jpg`. Conferidas só na imagem, não no jogo.
- Próximo passo: OK dela para as artes. Depois, na cópia de teste: miolo e lados no `GAGART.DAT` (o miolo entra como as pinturas, só nos pontos que ainda são os da moldura), e os lados desenhados no `presenter.cpp`, escolhidos pela moldura que está na tela.
- O miolo em alta troca a decisão antiga de deixar a moldura em pixel, só para estas seis. Ícones, letras e números do jogo por cima continuam em pixel.
- Falta: 21:9 e 32:9 (segunda geração, para fora da de 16:9); a batalha do III (`DT15_0001`: beira esquerda igual à do mapa, direita diferente entre as linhas 43 e 359); o que mostrar nas telas sem moldura (títulos do III e do IV, narrações).
- Pedido dela, 2026-12-24, repassado pela coordenadora: "fez uma moldura para telas em 4x3 em monitores 16x9 ou maior [...] e para os outros jogos anotarem pro Antigravity fazer o mesmo".
- Pedido completo, modelo (Seventh Seal) e passos: `C:\src\PARIDADE_DOS_JOGOS.md`, seção 7. Ela escolhe a amostra, e se vem ligada de fábrica, antes de aplicar.
- Particularidade: aqui a tela é 4:3 o jogo inteiro (A4 não feito), então a moldura fica à vista também no mapa, encostada na moldura pintada do jogo. As amostras têm de incluir o mapa, não só título e menu.
- Largura de cada lado, em pontos de uma tela de 480 de altura: 107 (16:9), cerca de 240 (21:9), 533 (32:9).

Arte que serviria (vista em 2026-12-24, sem amostra montada; originais em `C:\src\Arte 2D para upscale\Legend of Heroes <III|IV|V>\originais\`):
| Jogo | Primeira ideia | Outras | Evitar |
|---|---|---|---|
| III | `interface/DT15_0000`: ramos e pedra esculpida da moldura do jogo | `fundos/DT13_0563` (pedra escura da abertura); `fundos/DT15_0009` (mapa-múndi, escurecido) | repetir a estátua da mulher, que já está à direita no mapa |
| IV | `interface/SYSTEM_0001`: faixa marrom dos painéis, arcos e folhas | `interface/SYSTEM_0011` (brasão vermelho); `fundos/SYSTEM_0041` (céu estrelado) | repetir a figura alada e o medalhão de `SYSTEM_0000`, que já estão à direita no mapa |
| V | `interface/DT09_0016`: roda de pedra escura com hera, a mais parecida com a roda do Seventh Seal | `interface/DT07_s1_frm_m` (cortina e violino); `fundos/DT09_0018` (mapa em sépia) | a faixa de baixo de `DT09_0016`, com o logotipo |

Onde mexer:
- Desenho: `runtime/common/presenter.cpp`, trecho `if (m_cfg.blurSides && ...)` (pinta a janela inteira antes da imagem 4:3) e a passada de cor `if (m_cfg.blurSides) pass(g.color...)`, que com moldura também tem de cobrir a janela inteira.
- Opção: hoje é sim ou não, `blurSides` em `runtime/common/config.h`; vira três valores. Mudar junto `config.cpp` (`kSides`, `screen_sides`) e `menu.cpp` (4 lugares com `blurSides`). Modelo: `Sides` e `set_side` do Seventh Seal.
- Leitura da arte: a DLL não abre os pacotes `LB DAT`; só `tools/lbdat.py` abre. Escolher entre ler da memória do jogo e gravar no `GAGART.DAT` pelo `tools/arte.py`, como as pinturas.
- Na memória hoje: III, a moldura em [0x4B20C8] (640x480, com paleta); IV, `g_frame` em `runtime/ed4/src/layers.cpp`. As duas só existem depois que o jogo as lê do disco: antes disso (título, abertura) não servem. V: só a borda do mapa é guardada.
