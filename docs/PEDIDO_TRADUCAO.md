# Pedido: tradução por lote, em três passos (japonês -> inglês)
Leitor: subagente. Cada lote é `work/lotes/<jogo>/<NNN>/`. Um passo só começa com o anterior gravado. O passo 3 é sempre de outro agente.
Ler INTEIROS antes: `contexto.md` (Bíblia do trecho) e `origem.tsv` (`## cena`, lugar, `KEY SCENE`, nota; depois `id<TAB>falante<TAB>japonês`; nos lotes U há uma coluna com o tipo e `[linhas x letras]`).
Conferir: `python -X utf8 tools/lote.py confere <jogo> <NNN> <passo>` até 0 erros. Gravar: `envia` no lugar de `confere`. Recusado: devolver a mensagem, não insistir. Depois do passo 2, ler `lint.txt` e corrigir só o que for erro de verdade.
Rascunho só em `work/tmp/lote_<jogo>_<lote>/`. Não criar subagentes, não commitar, não usar internet nem tradução existente.
Personagem com menos de 18 anos, ou que pareça ter: romance e duplo sentido ficam simples, sem nada sensual, e nada é acrescentado.

## Códigos
- `{N}` é quebra de linha do original: ignorar e escrever corrido; a reinserção quebra de novo. Exceção: poema, canção, lista e menu.
- Outras etiquetas `{...}` e `%s`, `%d`: manter todas, na posição que faz sentido. `%s` recebe um nome: a frase tem de funcionar com qualquer nome.
- Só ASCII: `...` e `--`, aspas retas. O falante é posto pelo jogo: não escrever o nome na fala.
- Título, alcunha, nome de pedra e citação vão entre aspas duplas (`"Lullaby"`), nunca simples. Só no III o título 《》 fica `<<...>>`.
- V, risada do Necros: ヒッヒッヒッ = `Hee-hee-hee`; イーッヒッヒッヒッ = `Eee-hee-hee-hee`; イィィィーッヒッヒッ = `Eeee-hee-hee!`; イッヒッヒッ (Lulu imitando) = `Ee-hee-hee`.
- Conferir o alinhamento id a id antes do `envia`: uma fala pulada desloca as seguintes. Cena duplicada: copiar o inglês da gêmea.
- 姉様 / 兄様 junto do nome de quem não é parente é carinho (`dear Dominique`), não parentesco.
- Uma fala pode ocupar vários ids seguidos: traduzir inteira e repartir em pontos naturais. Todo id recebe texto.

## Mundo comum
- Nome e termo do glossário: exatamente o que `contexto.md` traz; ele é igual nos três jogos.
- "Recurring lines": canção, lenda e profecia usam o inglês fixado, sem variar, mesmo que outra frase soe melhor.
- Nada de fato de outro jogo que esta cena não diga. Se a cena parece contradizer outro jogo, traduzir o que ela diz e avisar no relatório.

## Passo 1: fidelidade (`passo1.json`, em inglês, curto)
`[{"scene_id":"","summary":"o que acontece e o que está por baixo","tone_profile":"","beats":[{"start_line_id":"","end_line_id":"","mood":"","pacing_hint":""}],"invariants":["fato, ironia, pista ou segredo que o inglês não pode perder nem revelar"],"cjk_notes":[{"line_id":"","resolved_subject":"","addressee":"","register_level":"","idiom_or_pun":"","subtext":"","source_stiffness":"wooden_telegraphic|intentional_terse"}]}]`
- `cjk_notes` só para linhas que enganam. No japonês, quase sempre: sujeito oculto, gênero não dito, com quem fala, keigo ou quebra dele, ～てしまう, ～てくれる, ironia, palavra escrita em kana que pode ser duas.
- Não traduzir as falas.

## Passo 2: localização (`passo2.tsv`: `id<TAB>inglês`, todos os ids, na ordem)
- Escrever como um bom roteirista de língua inglesa: o que essa pessoa diria nesse momento. Reler em voz alta; se soar traduzido, reescrever.
- Sentido, intenção, piada, pista e segredo do passo 1 ficam. Nada acrescentado que mude fato.
- Voz, glossário e frases que voltam são obrigatórios. Mesmo japonês na mesma situação, mesmo inglês.
- O roteiro é cheio de `・・・`: reconstruir em frases vivas. `...` e `--` só quando a pessoa hesita ou é cortada.
- Tamanho: não cortar conteúdo; frase enxuta com todo argumento, motivo e piada. Fala que virou bilhete é erro grave. Só campo de tamanho fixo (lotes U) obriga a encurtar.
- Textos `exe_*`: o espaço do começo ou do fim cola ou alinha pedaços na tela; mantê-lo.
- Decalques proibidos:
  - 仕方がない, しょうがない = "Fine", "What else can we do?", "That's how it is", variando; nunca "It can't be helped".
  - やはり, さすが: "I knew it", "Trust Thomas to...", ou nada; nunca "As expected of".
  - まさか = "No...", "You don't mean--"; nunca "It can't be...!" toda vez.
  - よろしくお願いします, 頼む, お世話になりました: o que se diz em inglês naquela hora ("I'm counting on you", "Thanks for everything").
  - なるほど nunca sempre "I see". そうか, そうですか: variar com a voz.
  - 許さない = "You'll pay for that", nunca "I won't forgive you".
  - 気をつけて = "Take care", "Watch yourself", conforme a cena. 頑張って = "Good luck", "You can do it", "Hang in there".
  - 大丈夫 conforme a cena: "Are you all right?", "I'm fine", "Don't worry".
  - あの人, この子, あいつ: he, she ou o nome, nunca "that person" ou "this child".
  - ～というのは, ～とは: refazer a frase, sem "To think that..." nem "What is known as".
  - Assunto pendurado no começo da frase, como no は: refazer.
  - 皆, みんな: "everyone" só quando faz falta. 一体 nunca sempre "on earth".
  - どうも, ええと, まあ, ほら, ねえ: só quando fazem falta. Riso (ふふふ, ははは, ほっほっほ): riso natural ou o tom da frase, nunca "Fufufu" nem "Hohoho".
  - 水くさい = "You shouldn't shut me out like that", nunca "Don't be a stranger". 反則, どんな顔して, これだもんな: o que se diz em inglês na hora ("There you go again").
- 交替, 代わる, 任せる: conferir quem rende quem e quem faz o quê; já saiu invertido.
- お兄ちゃん, お姉ちゃん, 兄ちゃん dito por criança ou conhecido não é parentesco: usar o nome, "mister", "miss". Só é irmão se a Bíblia disser.
- Fala repetida que está em "Already translated elsewhere": mesmo inglês, salvo se a situação mudou.
- Placa de estrada: uma linha por destino, com a direção repetida e sem alinhar com espaços: "West: Baloa, 603 milo". O `confere` mostra como escrever.
- "!?" e nunca "?!". Item citado em conversa comum, em minúsculas ("a boxed lunch"); maiúsculas só quando o jogo mostra o item.
- "guys" não serve para adulto falando a adultos. やったね, やった: "We did it!", "Yes!", conforme quem fala; não "I did it" fixo.
- Entrada no grupo: "X joined the party." nos três jogos.
- Frase de loja, menu, baú, guilda, placa e bordão: procurar o inglês já aprovado em `traducao/<jogo>/en/*.tsv` antes de escrever outro.
- 頑張る nem sempre é "do your best"; さん entre vizinhos não é "Mr."; sem gíria de hoje ("cool", "weirdo", "just saying", "big leagues"); ご苦労 não é "Thank you for your hard work".
- Rei e nobre em fala formal não contraem ("cannot", "will not"); os demais contraem.
- Título entre 《》: manter como está no inglês já aprovado do mesmo jogo.
- うん respondendo a proibição ou pergunta negativa é "I won't", "No". Inglês americano sem britanismo ("Mind how you go", "splashed out", "go off someone").
- O `confere` lista "mania de tradução": reescrever cada uma, salvo quando for mesmo a frase certa.

## Passo 3: auditoria (`passo3.json`)
Regras e formato: `C:\src\The War on Genesis Project\docs\PEDIDO_TRADUCAO.md`, seção "Passo 3: auditoria" (só leitura), trocando coreano por japonês. Também bloqueia: nome comum da trilogia diferente do glossário e fato de outro jogo revelado antes da hora.

## Lotes U: itens, golpes, monstros, mapas, menus, sistema
- "On a list or menu label ... write exactly": forma curta obrigatória na lista; em fala, usar o nome inteiro do glossário.
- `[2x18]` = no máximo 2 linhas de 18 letras; `confere` recusa o que passa. Encurtar sem abreviar.
- Nome: iniciais maiúsculas, sem artigo, palavra que identifica no começo. Mesma coleção, mesmo molde. Nomes diferentes em japonês, nomes diferentes em inglês. O mesmo item nos três jogos, o mesmo inglês.
- Descrição: frase curta e viva, sem repetir o nome. Menu: a palavra mais curta que um jogador entende.
- Mensagem interna do motor: inglês técnico simples.

## Entrega: quem traduz (passos 1 e 2)
- Ler tudo até o fim, em partes. Traduzir por cena, na ordem, lendo a cena. Nenhum script gera tradução ou resumo.
- `passo1.json`: `confere` até 0 erros, `envia`. Só então `passo2.tsv`: `confere` até 0 erros, `envia`, ler `lint.txt`.
- "Database already open" no `envia`: outro lote está gravando; esperar 20 s e repetir.
- Estilo aprovado pela dona: natural, narrado, como um bom conto de aventura em voz alta.
- Escrever em partes, acrescentando. No fim, reler tudo uma vez como leitor de língua inglesa e reescrever o que soar traduzido.
- Não editar `tools/`, `docs/`, `traducao/` à mão, nem outro lote.
- Relatório de até 12 linhas: cenas e falas; resultado de `confere` e `envia`; nomes que faltam no glossário (japonês = sugestão); contradição com a Bíblia; as 3 falas de mais dúvida (id, japonês, inglês, por quê).

## Entrega: quem audita (passo 3)
- Agente diferente do que traduziu. Ler o japonês e o inglês de TODAS as linhas, com `contexto.md` e `passo1.json` ao lado.
- Problema que bloqueia: consertar com `Sugestão: ...` no `passo3.json`, `aplica`, ler o antes e depois, `confere` e `envia` do passo 2, e só então marcar a cena como aprovada e fazer `confere` e `envia` do passo 3.
- Não reescrever por gosto: só erro de sentido, voz errada, glossário, piada ou pista perdida, frase que soa traduzida.
- Relatório de até 12 linhas: cenas aprovadas; quantas linhas mudaram, por tipo de problema; as 5 mudanças mais importantes (id, antes, depois); erro que se repete e que os próximos lotes devem evitar; nomes para o glossário.
- Frase dura que já está num lote aprovado: não mudar; pôr no relatório o id, o texto atual e a sugestão pronta. A sessão principal troca em todos os lotes.
- あの子, お姉ちゃんたち: o nome da pessoa ou "him/her/us", nunca "that child", "we misses". お姉ちゃん e おじさん falando de si mesmo é "I".
- Aviso "britanismo" do `confere`: usar a forma que ele sugere, ou outra americana. No fim, `tools/americano.py` troca o que sobrou.
- `{N}` no meio de fala corrida: tirar (a gravação quebra as linhas). Fica só em lista, placa, baú, carta e verso.
- Narração (`{x14}` no ed3, caixa sem falante) fica no passado ("There was a book..."). Aviso que fala com quem joga (あります, ますか) fica no presente ("There is a book... Will you read it?").
