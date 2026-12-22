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
