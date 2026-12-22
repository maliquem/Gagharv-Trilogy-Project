# Pedido: extrair e reinserir o texto de um jogo (um agente por jogo)
Leitor: subagente. Pasta do projeto: `C:\src\The Gagharv Trilogy Project`. Ler antes: `docs/PLANO.md`, `tools/lbdat.py`, `tools/falcom_text.py`.
Modelo pronto de entrega: `C:\src\The War on Genesis Project\docs\formatos\zephyr.md` e `tools\zephyr\` (só leitura).

## 1. Entrega, por jogo (slug: ed3, ed4, ed5)
1. `tools/<slug>/extract.py`: lê `work/game/<slug>/` e grava `traducao/<slug>/extracted/scenes/<cena>.json` e `extracted/manifest.json`.
2. `tools/<slug>/insert.py`: lê `id -> texto` e regrava os pacotes numa pasta de saída, nunca em cima da cópia. Texto maior que o original tem de caber: refazer ponteiros, saltos e tabelas do roteiro. `--check` roda as provas.
3. `docs/formatos/<slug>.md`: um fato por linha, estado e próximo passo no topo, até 150 linhas.

## 2. Formato das cenas (gametrans)
- Lista JSON em UTF-8: `{"id": "<cena>_<NNN>", "source": "japonês normal", "speaker": "nome em japonês, se houver", "notes": "file=... | cat=... | max_bytes=... | contexto"}`.
- `source` do ed3 e ed5: já decodificado para hiragana e katakana comuns.
- `cat`: dialogo, cutscene, nome, item, habilidade, monstro, mapa, ui, sistema, batalha, missao, livro, credito.
- Cena = conversa ou evento inteiro, na ordem do roteiro, até 40 linhas; maior que isso, dividir em ponto natural.
- Uma caixa de fala = uma linha. Quebra dentro da caixa = `{N}`. Outros códigos ficam visíveis como etiqueta `{...}`, documentados.
- Texto idêntico fora de diálogo: uma linha só; o manifesto aponta todos os lugares.
- Fala diferente por condição (progresso da história): `notes` diz a condição ou a ordem.
- Nome da cena na ordem da história quando der para saber (capítulo, mapa, evento). Dizer o critério no `.md`.

## 3. Provas obrigatórias
- Reinserir o texto original sem mudança devolve todos os arquivos byte a byte iguais (entrada não tocada: manter os bytes comprimidos originais).
- Reinserir texto de teste mais longo e reler com o extrator devolve o mesmo texto, com todos os saltos do roteiro apontando para a mesma instrução de antes.
- Varredura de sobra: procurar japonês (nas duas codificações) em TODOS os arquivos, no executável e nas DLLs, e listar o que ficou de fora, com motivo.
- Script demorado: dividir e rodar em paralelo, cerca de 1 minuto cada; no máximo 4 processos por agente (há outros dois agentes na máquina).

## 4. Também documentar no `.md`
- Máquina de roteiro: tabela de comandos e tamanhos, lida do executável. É o que permite mudar o tamanho dos textos.
- Fontes: arquivo ou GDI, tamanho da célula, como o motor desenha ASCII e japonês, largura fixa ou proporcional, endereço do avanço no código.
- Caixas: letras por linha e linhas por caixa de cada tipo de texto; quem quebra a linha (motor ou roteiro).
- Entrada de nome: se o jogador pode trocar nomes, e que códigos os inserem no texto.
- Imagens com texto japonês: exportar em PNG para `work/img/<slug>/` e listar em `docs/formatos/<slug>_imagens.tsv` (arquivo, entrada, texto japonês, onde aparece). Documentar o formato de imagem do jogo.
- Vídeos e animações: arquivo, codec, resolução, se há fala ou texto na tela.
- Modernização, só descrever: API gráfica, resolução interna, bits por pixel, tamanho da área de mapa desenhada, camadas (cenário, sprites, interface), laço principal e trava de velocidade, entrada, som, música, saves e onde ficam, leitura do disco na abertura. Não remover proteção nenhuma.

## 5. Regras
- Não abrir jogo nem instalador. Análise estática apenas. Desmontador: `C:/Users/Jael/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin/llvm-objdump.exe -d -M intel --no-show-raw-insn`.
- Arquivo temporário só em `work/tmp/<slug>/`, com caminho completo. Nunca em `/tmp` nem em `%TEMP%`.
- Não baixar nem instalar nada. Não consultar tradução existente. Não criar subagentes.
- Só mexer em: `tools/<slug>/`, `traducao/<slug>/extracted/`, `work/img/<slug>/`, `work/tmp/<slug>/`, `docs/formatos/<slug>*`. `Jogos/`, `work/discs/`, `work/game/` e `work/raw/` são só leitura.
- `tools/lbdat.py` e `tools/falcom_text.py` são comuns aos três: não alterar; defeito ou falta vai no relatório.
- Python com `-X utf8 -I`. Script com nome de módulo do sistema quebra o import: evitar.
- Código mínimo, no estilo de `tools/lbdat.py`. Comentário só do porquê. Não commitar: a sessão principal faz isso.
- Não afirmar sem medir. O que não foi descoberto vai escrito como "não descoberto".
- Relatório final: até 15 linhas (contagens por categoria, provas feitas, o que falta, riscos).
