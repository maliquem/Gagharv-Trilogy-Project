# Pedido: fichas de cena e de voz (leitores, Tempo 1b)
Estado (2026-12-22): vale para ed3, ed4 e ed5. Cada leitor faz só as partes que leu inteiras (`work/leitura/<jogo>_<n>.txt`).
Uso: a Bíblia do jogo é montada juntando estas fichas. O tradutor recebe UMA cena sem ter lido o jogo.
Falante: em `traducao/<jogo>/extracted/scenes/*.json` ele foi corrigido depois da leitura (o nome segue o ramo do roteiro). Usar esse campo, não o do .txt. Nota `falante incerto: A/B` = decidir pelo texto e dizer em `nota`.
Nomes em inglês: exatamente os de `traducao/serie/nomes.tsv` (só leitura). Discordância vai no relatório.

## Saída 1: `docs/leitura/<jogo>_cenas_p<N>.tsv`
Colunas: `cena`, `ordem`, `arco`, `lugar`, `chave`, `nota`. Uma linha por cena das suas partes com fala, diálogo ou narração; nenhuma pode faltar.
- `ordem`: inteiro na ordem da HISTÓRIA = capítulo x 1000 + posição aproximada dentro do capítulo (0 a 999). ed3: prólogo 0, caps. 1 a 7, final 8. ed4: prólogo 0, partes 1 a 4, epílogo 5. ed5: prólogo 0, capítulos em sequência. Cena de moradores que vale por muito tempo: a primeira vez.
- `arco`: `cap_0`, `cap_1` e assim por diante. `lugar`: em inglês.
- `chave`: `sim` para abertura, clímax, revelação, morte, romance, final, poema, canção, trocadilho ou enigma; senão `nao`.
- `nota`: até 200 caracteres, em inglês: quem está presente, o que acabou de acontecer, com quem se fala, que segredo não pode ser entregue. Não resumir o que a cena já diz. Cena simples de moradores: nota curta ("Villagers after X; each block is a separate person").

## Saída 2: `docs/leitura/<jogo>_vozes_p<N>.tsv`
Colunas: `falante` (japonês exato), `genero` (m, f ou ?), `idade`, `registro`, `pronome`, `cadencia`, `nota`, `ids` (2 ou 3 falas típicas).
- Todo falante com 5 falas ou mais nas suas cenas, e figurante importante com menos. Contar com script.
- `registro` e `cadencia` em inglês e concretos: o que o tradutor faz com a voz (frase curta, sem contração, resmunga, enrola), não a gramática japonesa.

## Saída 3: `docs/leitura/<jogo>_ecos_p<N>.tsv`
Colunas: `japones` (trecho exato), `ids`, `tipo` (leitmotif, foreshadowing, running_gag, cross_game_echo), `ingles_sugerido`, `nota`. Profecia, canção, oração, lenda, bordão, promessa e título que voltam.
- Verso e profecia: inglês com ritmo, sem rima forçada.

## Regras
- Trabalhar do que já leu; reabrir só o trecho em dúvida. Script próprio em `work/tmp/<jogo>_p<N>/`, nunca no scratchpad comum.
- Conferir por script: toda cena das suas partes está na Saída 1; todo id citado existe; todo `japones` dos ecos existe no roteiro; nada de japonês nos campos em inglês.
- Sem commit, sem internet, sem mexer em outro arquivo. Relatório de até 10 linhas: contagens, conferência e dúvidas que mudam a tradução.
