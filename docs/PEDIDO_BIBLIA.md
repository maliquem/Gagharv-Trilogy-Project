# Pedido: leitura do roteiro e Bíblia por jogo (japonês -> inglês)
Estado (2026-12-22): regras definidas. Começa quando as três extrações estiverem prontas.
Dois tempos: (1) cada agente lê o jogo INTEIRO e entrega `docs/leitura/<jogo>_nomes.tsv` e o resumo; (2) a sessão principal fecha `traducao/serie/nomes.tsv` com os três; só então cada agente escreve `biblia.json` e `cenas.tsv`.
Objetivo: um tradutor que recebe UMA cena, sem ter lido o jogo, acerta quem fala, com quem, em que ponto da história e com que voz.
Formato de `biblia.json` e `cenas.tsv`: `C:\src\The War on Genesis Project\docs\PEDIDO_BIBLIA.md`, "Saída 1" e "Saída 2" (só leitura), trocando coreano por japonês.

## 1. Entradas
- `traducao/<jogo>/extracted/scenes/*.json`: é a prova. Códigos em `docs/formatos/<jogo>.md`.
- `traducao/serie/nomes.tsv` (`japones`, `ingles`, `nota`): obrigatório; discordância vai em `duvidas`.
- `docs/leitura/cronologia.md` e `nomes_oficiais.tsv`: pista, não regra.

## 2. Tempo 1: leitura
- Ler tudo, em blocos. Nada de amostragem. Não procurar tradução existente. Sem internet.
- `docs/leitura/<jogo>_nomes.tsv`: `japones`, `ingles_sugerido`, `tipo`, `gênero`, `cenas` (primeira e a que prova), `nota`. Todo nome de pessoa, lugar, povo, organização, deus, moeda, magia, obra e lenda.
- Marcar com `comum` na nota tudo o que é do mundo: Gagharv, continentes, barreiras, igrejas, deuses, magia, calendário, datas, navios, e quem aparece ou é citado em outro jogo.
- `docs/leitura/<jogo>.md`, até 80 linhas: enredo na ordem; datas ditas no texto; o que o jogo afirma sobre os outros dois continentes; segredos e a cena em que se revelam.

## 3. Regras do mundo comum
- Ordem no mundo: ed4 (936), ed5 (943), ed3 (992). A mesma pessoa pode ter outra idade, título ou nome em outro jogo: registrar a idade em cada um.
- Identidade escondida: `notes` diz a partir de que cena é conhecida NESTE jogo. Nome revelado em outro jogo não entra na fala antes disso.
- Quem num jogo é lenda e no outro é pessoa viva: o mesmo nome em inglês, e o tom de lenda fica no jogo em que é lenda.
- Frase, canção, poema, profecia ou título de livro que volta em outro jogo: `callbacks` com `kind: cross_game_echo`; a sessão principal iguala os três.
- Contradição entre os jogos: traduzir o que cada um diz, registrar em `duvidas`; não consertar.

## 4. Nomes
- Grafia própria e fiel ao japonês (decisão dela). Nome real reconhecível volta à forma original (トーマス Thomas, ミッシェル Michel, ガウェイン Gawain, アルフレッド Alfred); inventado: grafia latina legível, sem romaji duro.
- Nome da Bandai só quando já é o certo.
- Palavra com sentido é traduzida (大蛇の背骨, 白き魔女); nome próprio fica.

## 5. Tratamento
- Proibido: -san, -sama, -kun, -chan, -dono, Senpai, Sensei, Onii, "Big Brother X", "Elder Sister".
- 兄さん, 姉さん entre irmãos: nome próprio ou "my brother" no fluxo. じいさん, おじいちゃん entre parentes: Grandpa ou Grandfather conforme a voz; para velho qualquer: "old man", "sir" ou o nome.
- 陛下 Your Majesty; 殿下 Your Highness; 閣下 Your Excellency; 様 e 殿 com nobre: Lord ou Lady, uma forma só por par em `relations`.
- Pronome e fim de frase são voz, não palavra: 俺, 僕, 私, わし, あたし, ～のじゃ, ～だぜ, ～ですわ viram ritmo e vocabulário. Registrar em `pronouns_cjk` e `cadence`. Nada de dialeto inglês de caricatura.
- Mudança de keigo para fala comum no meio da relação é fato da cena: registrar.
- Prosa: inglês falado e natural, com contrações conforme a voz. Sem thee, thou, 'tis. Sem gíria moderna. Grafia americana.

## 6. Regras gerais
- Dúvida que muda a tradução (identidade, gênero, parentesco, vivo ou morto, ordem): conferir no texto; sem resposta, `duvidas` com a leitura mais provável. Nunca inventar. Fato de fora: `[externo]`.
- Texto da Bíblia em inglês; `duvidas` em português.
- Só escrever em `docs/leitura/<jogo>*`, `traducao/<jogo>/biblia.json` e `cenas.tsv`. Sem commit.
- Entrega: `python -X utf8 tools/biblia.py confere <jogo>` com 0 erros.
- Relatório de até 15 linhas: contagens, dúvidas com `decisao_dela: true`, o que não foi conferido.

## 7. Tempo 2: parte editorial (um agente Opus por jogo)
- As fichas (`docs/PEDIDO_FICHAS.md`) e a tabela de nomes já dão cenas, vozes, ecos e glossário: `python -X utf8 tools/monta.py <jogo>` monta tudo em `traducao/<jogo>/biblia.json`. Não editar esse arquivo: ele é refeito.
- Escrever só `traducao/<jogo>/editorial.json`, com `bible`, `voices`, `relations`, `callbacks`, `glossary` (extra, se faltar), `duvidas`, nos formatos da Saída 1.
- Ler: `docs/leitura/<jogo>_p*.md` inteiros, `cenas.tsv` inteiro, `biblia.json` (vozes e ecos), avisos em `work/biblia/<jogo>_avisos.txt`, cronologia seção 1. Abrir no roteiro as cenas que definem relação, voz e segredo; não reler o jogo todo.
- `bible`: todos os campos, concretos. `prose_guidelines` e `style_anchors` neutros por enquanto: o caminho de estilo é escolha da Jael e entra depois.
- `voices`: os 25 a 40 principais, com `vocabulary`, `verbal_tics` e 2 a 3 `signature_lines_en` traduzidas de falas reais (id na `notes`); e os falantes que os avisos dizem estar sem ficha. Uma pessoa com vários rótulos de falante tem voz igual em todos. Campo não citado fica como na ficha.
- `relations`: todo par que se trata de modo próprio (nome, apelido, título, mudança no meio da história, com a cena da mudança). Pelo menos 60.
- `callbacks`: a lista final inteira, revista. Trecho que é parte de outro: uma entrada só, com a frase completa em `canonical_en` e todos os trechos em `trigger_phrases`. Dois ingleses para o mesmo japonês: escolher um. Verso com ritmo. Termo de glossário não é eco.
- Eco que volta em outro jogo: `kind: cross_game_echo`, e a nota diz qual jogo.
- `duvidas`: contradições, gênero sem prova, piada que muda, com `decisao_dela: true` só no que muda a obra para quem joga.
- Entrega: `monta.py` sem aviso novo e `biblia.py confere <jogo>` com 0 erros.
