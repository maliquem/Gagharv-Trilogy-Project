# Plano: trilogia Gagharv (ED3, ED4, ED5), japonês e modernização
Estado (2026-12-23): texto dos três jogos 100% traduzido e inserido; movimento suave, HDR, letra em alta resolução e instalador em `main` (0c5ff0e), compilados e com autoteste ok. Duas revisões corrigidas. Percurso por saves montados e atalhos, não em partida corrida. Fotos em `docs/fotos_teste` (fora do git).
PARADO em 2026-12-23, 22h, para ela reiniciar o PC; só retomar quando ela mandar. Nada rodando. Ajustes de fábrica (letra original, Maximum) prontos no branch `base-revisao` (1e84d39), ainda fora da `main`; o agente foi interrompido no meio das fotos de prova com a letra original e não entregou relatório.
Próximo passo: 1) ver as fotos em `work/tmp/runtime/base_rev/fa3`, `fa4`, `fa5` e refazer as que faltam (rótulos do IV, escolhas do IV e do V, comparação de equipamento, 1920x1080 e 640x480); 2) juntar `base-revisao` na `main`, compilar as três DLLs, autotestes; 3) refazer `dist/` (o atual é de antes das escolhas dela: abre em Sitka) e entregar; 4) decisões da linha seguinte; 5) medir desempenho e abrir janela visível, com o OK dela. Limpeza feita em 2026-12-23 com o OK dela (cerca de 41 GB); saves e roteiros de teste em `work/guardado`; cópias de jogo que restam para teste: `work/teste/<jogo>`, `work/tmp/runtime/ed5_texto/jogo_ed3`, `ed4_camadas/jogo`, `ed5_camadas/jogo`. Falta apagar, com novo OK: `base_rev` e essas três cópias depois da junção; `work/teste` e `work/wt` depois de ela aprovar a build.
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
- Laterais: preto liso de fábrica; imagem desfocada como opção (A5).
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
- `work/discs/<slug>`: disco aberto. `work/game/<slug>`: cópia instalada. `work/raw/<slug>`: entradas já descomprimidas.
- Base da modernização: `C:\src\The War on Genesis Project\runtime\common` (só leitura; copiar). Régua: `C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`.
- Base da tradução por lotes: `C:\src\The War on Genesis Project\tools\lote.py` e `docs/PEDIDO_TRADUCAO.md`.

## Arte 2D ampliada (Nano Banana 3)
- Pedido dela, repassado pela sessão coordenadora `local_249e1350-6b1b-4c9d-90b8-005e449d4fb8` (2026-12-22): juntar a arte 2D para ela ampliar.
- Entregue: `C:\src\Arte 2D para upscale\Legend of Heroes III|IV|V` (130, 113 e 223 imagens, com `indice.tsv`). Grades, envio e aprovação ficam com a coordenadora.
- Fora do primeiro lote: imagens com `texto=original` (163), `DT14_0014_p02` do ed3 (paleta duvidosa), ícones 16x16 e 24x24, rostinhos 32x32 do ed4.
- Cena 16:9 volta com a arte original no centro, na mesma escala.
- Só ampliar, sem laterais: ed3 `DT13_0876` e `DT13_0275`. Esperando o logo em inglês: ed5 `DT07_sc03_bg2`.
- Falta decisão dela (a coordenadora pergunta): cena 16:9 no lugar das laterais pretas nessas telas. Até lá valem as laterais pretas.
- Falta: com o inglês das imagens pronto, exportar a arte sem letras em `originais_sem_texto\<categoria>\` e redesenhar o texto depois do upscale.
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
