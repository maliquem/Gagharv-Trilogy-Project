# Instalador dos três jogos

## Estado (2026-12-23, branch `instalador`)
- Pronto e testado nos três jogos com o conteúdo de agora: texto inteiro e imagens de rascunho. O pacote de `dist/` é só teste.
- Pacote: ed3 4,8 MB, ed4 2,2 MB, ed5 5,1 MB; `LegendOfHeroes-Gagharv-English-Setup.exe` com os três, 12,2 MB.
- Próximo passo: 1) juntar em `main`; 2) com fonte e imagens finais e os branches `ed4-camadas` e `ed5-camadas` juntados, compilar as DLLs e rodar `tools/pacote.py`; 3) rodar os testes; 4) ela testar uma cópia.

## Pendências de outras áreas
- Pasta com letras fora da tabela do Windows (medido, Windows em português): nenhum dos três abre com japonês, e o instalador avisa. Com espaço ou acento, os três abrem; o ed4, só com a DLL de 0a6ee2c e 0f1b3a2 em diante. Não foi medido se o jogo sem a DLL também falha.
- Segundo vídeo do ed4 (logotipo do ED4OP2): entra sozinho no pacote quando ela escolher a versão. Ver "Vídeo do ed4".
- `tools/junta.py ed5` com 1195 imagens leva 21 min (medido em 2026-12-23): `imagens.grava` refaz o arquivo inteiro a cada imagem. Passa do limite de 10 min da fila.
- Manual: a lista de jogos de cada recurso (`@quick_save@` e afins em `installer/README.txt`) é lida de `runtime/<jogo>/src` ao empacotar. Recurso que nenhum jogo tem some do manual.
- Hoje no manual: F5/F9, Text e Dialogue no III e IV; Tab, F12, F8 e Saves só no III. A página Sound do III entra ao juntar com `main` (`71c9ac8`), e o resto do IV e do V entra sozinho quando `ed4-camadas` e `ed5-camadas` forem juntados.
- F1 como segunda tecla do menu: nenhum jogo liga `g_secondMenuKey`; o manual não a cita. Se um jogo ligar, a linha volta sozinha.

## Montar
- Um jogo: `python -X utf8 tools/pacote.py ed3` pela fila. Sem nome: os três. Precisa de `runtime/<jogo>/build` compilado.
- `--pronto`: usa `work/teste/<jogo>_saida` como está, sem rodar `tools/junta.py`.
- `tools/junta.py` esvazia `<jogo>_saida` antes de gravar (menos `.ovl` e `.avi`) e para se houver ligação do Windows no caminho ou dentro.
- O pacote não sai se há linha sem tradução ou recusada, se falta o programa do jogo, ou se `<jogo>_saida` tem arquivo que o original não tem (fora os `.ovl`).
- O programa sai com todos os jogos que já têm `work/tmp/instalador/<jogo>.zip`. A janela mostra só esses.
- Conteúdo novo não pede mudança de código: o empacotador compara a saída com `work/game/<jogo>`.

## O que vai no pacote
- `GAGART.DAT` de cada jogo (33, 5 e 33 MB): as pinturas ampliadas, feitas por `tools/arte.py`. É a única arte do jogo que vai inteira; o resto é só diferença. Por isso o programa passou de 14 para cerca de 85 MB.
- `files.txt`: G dado do jogo; F arquivo trocado (origem, somas, tamanho, diferença); B arquivo do jogo e onde está no disco, com soma; D o dado que só o disco tem.
- Diferença: trechos copiados do original da pessoa e bytes novos.
- Entradas comprimidas de `LB DAT`: o instalador abre a do original, aplica a diferença e comprime de novo (`Lb` em `Setup.cs`, a mesma conta de `tools/lbdat.py`). O resultado é conferido por soma.
- Bytes novos por jogo, contando DLL e manuais: ed3 11,9 MB, ed4 7,8 MB, ed5 10,8 MB, antes de comprimir.
- Limite: nas imagens em que o desenho novo cobre o fundo, os pontos do fundo que mudaram vão junto. No ed3 são as narrações e o logotipo em DT13 e DT14.
- Limite: `.mmv` do ed5 (DT07, DT08) não é aberto; vão 5,8 MB de quadros já codificados. Em `sc03_07.mmv` (0,8 MB) há brilho e anéis da Falcom. Para reduzir: portar o codificador de `tools/ed5/images.py` para C#.
- Licenças: FSR 1 (MIT), MinGW-w64, LLVM e o crédito do efeito de TV, em `installer/LICENSES.txt`. O texto do FSR vem de `runtime/common/LICENSE-FSR1.txt`.

## O que o programa faz
- Pasta do jogo instalado: troca os arquivos. Pasta vazia ou nova: copia antes o jogo do disco.
- Disco: ISO, unidade ou pasta. Opcional se o jogo já está instalado; sem ele o jogo continua pedindo o DVD.
- Dado do disco vai para `DISC\EDn_XP\...` na pasta do jogo, onde `disc::mount` procura.
- Espaço por jogo a partir do disco: 4,0 a 4,1 GB. Só o dado do DVD: 2,3 a 2,8 GB.
- Pasta `gagharv_patch`: `journal.txt` (plano; a linha `state` diz de que jogo é, e o cartão de outro jogo é recusado; sem o nome, de instalador antigo, vale para qualquer um), `original`, `changed` (o que alguém mudou depois de instalar; da segunda vez em diante, com `.2`, `.3`), `new` (temporária).
- Dado do disco estragado no mesmo tamanho: Conferir e Instalar leem a soma (2 a 3 GB), pedem o disco e liberam ISO e DVD. Enquanto ninguém aperta um dos dois, a janela só olha o tamanho.
- Falha ou janela fechada no meio: desfaz. Programa encerrado: Instalar termina, Remover desfaz.
- Atualização que falha: volta ao jogo original em japonês, não à versão anterior.
- Remover: devolve os originais e tira o dado do disco. O jogo instalado a partir do disco fica, em japonês.
- Remover pergunta de saves automáticos, rápidos e ajustes; normal é "não". Registros (`gagharv_runtime.log`, `gagharv_crash.log`) saem sempre. Saves do jogo e fotos nunca saem.
- Administrador: o programa não pede. Se a pasta não deixa, avisa e nada muda.

## Vídeo do ed4
- O pacote leva `LIB\ED4OP1.ovl`: 0,82 MB, 126 KB comprimido. O filme fica o original da pessoa.
- Com logotipo escolhido, leva também `LIB\ED4OP2.ovl`: 6,6 MB, cerca de 0,98 MB comprimido.
- A DLL desenha os dez textos sobre o filme durante a execução. Formato e conta: `runtime/ed4/src/movie_words.h` e seção 2.6 de `docs/modernizacao_ed4.md`.
- Gerador: `python -X utf8 tools/legenda_filme.py SAIDA.ovl` (precisa de ffmpeg). `tools/pacote.py` roda sozinho, depois de `tools/junta.py`; com `--pronto`, usa o que estiver em `work/teste/ed4_saida/LIB/`.
- Fonte e logotipo: `traducao/escolha.json`, gravado por `tools/imagens_finais.py`. Rodar esse e empacotar de novo basta. Textos e lugares: `tools/desenha_filme.py`.
- Arquivo `.avi` em `work/teste/ed4_saida` nunca entra no pacote.
- O `.ovl` guarda o tamanho do filme original (58,2 MB). Com outro filme no lugar, a DLL não desenha nada e anota no registro.
- Caminhos recusados: o filme inteiro em inglês dava 27,5 MB de diferença; guardar o fundo limpo quadro a quadro dava 22 MB (medido, 6 textos sobre pintura).

## Testes
- `tests/instalador.py ed3|ed4|ed5 [parte ...]`: instalar, conferir, atualizar, remover, recusas, 5 pontos de parada na instalação, 4 na atualização, 3 na instalação do disco, 1 na remoção, só leitura, sem permissão, ISO e pasta de disco. Até 5 min por jogo.
- A pasta dos testes tem espaço e acento. Saves de mentira, em `USERPROFILE` próprio.
- `GAG_SETUP_STOP=ponto` para o programa ali; `GAG_SETUP_FREE=bytes` finge pouco espaço.
- `tests/instalador_fotos.py`: a janela escondida nos dois idiomas, 100%, 150%, 200% e larga; acusa texto cortado, sobreposto ou fora. Fotos em `work/tmp/instalador/fotos`.
- Jogos abertos depois de instalados do ISO, escondidos e sem disco: ed4 título e falas em inglês; ed5 menu e falas em inglês; ed3 menu, narração e logotipo da abertura em inglês, sem chegar à primeira fala (a abertura passa de 6 min).
- Fotos: `work/tmp/instalador/jogos_*.png`.
- `janela` (parte de `tests/instalador.py`): os mesmos trabalhos pela janela escondida, sem clique.
- `cliques` (outra parte): o programa de verdade numa área de trabalho invisível, com cada botão apertado por mensagem: idioma, caixas, Pasta, ISO, Instalar, Conferir, Remover (Cancelar, Não, Sim) e fechar durante a instalação. Não usa o mouse nem o teclado. Código em `tests/instalador_cliques.py`.
- Não testado: unidade de DVD real, Windows em outro idioma, usuário sem administrador, leitor de tela, mouse e teclado de verdade, botão DVD.

## Origem do código
- `C:/src/The War on Genesis Project`, commit `ac282d4`, mais dois acertos de alinhamento e o teste de texto cortado da pasta de trabalho de 2026-12-23.
- Cortado de lá: vídeos com ffmpeg, som de CD, imagens coreanas, nomes nos saves, cue/bin.
