# Instalador dos três jogos

## Estado (2027-01-02, `main`, `v1.1.0`)
- `dist/LegendOfHeroes-Gagharv-English-Setup.exe`: 117,43 MB (`117.426.688` bytes, `AssemblyVersion 1.1.0.0`, sha256 `4f56c1fbe62c04740cc0ad0e400fe0f61d761cce281de5fdf46511a30e88b324`) com os três jogos: revisão editorial completa `/revisar-traducao` v1.1.0 (875 falas polidas nas Fases 1–3 com Juiz Cego A/B + auditoria de fidelidade Etapa 3B, 1.334 `VoiceProfile`s e 4.944 termos de glossário 100% travados, quebra sintática por programação dinâmica `tools/syntactic_wrap.py` eliminando 10.824 órfãs de fim de linha sem linhas curtas degeneradas nem páginas extras e 0 defeitos nos painéis HTML e em `insert.py --check`), 60/90/120 FPS, Turbo até 6× em qualquer situação com velocidades separadas para batalhas e resto + atalhos remapeáveis `Turbo +`/`Turbo -` (`=`/`-`), mouse em pixels nativos sem pulos automáticos e ponteiros HD inspirados no IV (`mouse_cursor.png`) substituindo todos os cursores antigos (mapa, menus, batalha e título), efeitos sonoros do V no título dos três jogos + menu F1/Home + modal Load (carregados em memória do `ED5_DT05.DAT` local com fallback procedural, zero bytes do jogo no pacote), ED3 sem flash do menu antigo na entrada/Load/Exit, menu F1/Home cacheado sem lag com `Palatino Linotype` e molduras/setas NB3, CRT aplicado só à janela de pixel art (`512×320` / `576×352` / `4:3`), títulos 5 itens padronizados com modal Load HD translúcido nos três jogos (III/IV/V) e `Option` → F1/Home (`BGM device`, `Sound effects`, `Message speed`, `Detail level`), FluidSynth 2.6.4 dormente até uso de SoundFont (SF2/SF3/DLS) na pasta `Soundfont`, fonte bitmap proporcional corrigida no IV (`84e2eca`), pinturas em alta, molduras e `ED4OP1.ovl` reconstruído por placa limpa temporal. No pacote: ed3 47,46 MB, ed4 22,65 MB, ed5 47,26 MB.
- `tests/instalador.py`: corrigido `installed()` (`OURS.rglob("*")` e exclusão de `.avi`) para conferir subpastas `menu_art/` e `Soundfont/`; `basico` e `instalador_fotos.py` aprovados nos três jogos.
- Próximo passo: arte nova ou texto mudado: refazer pastas pela seção 2.1 de `docs/RETOMADA.md`, rodar `tools/arte.py`, `tools/pacote.py` e os testes de baixo.

## Pendências de outras áreas
- Pasta com letras fora da tabela do Windows (medido, Windows em português): nenhum dos três abre com japonês, e o instalador avisa. Com espaço ou acento, os três abrem; o ed4, só com a DLL de 0a6ee2c e 0f1b3a2 em diante. Não foi medido se o jogo sem a DLL também falha.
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
- `GAGART.DAT` de cada jogo (41, 9 e 41 MB): as pinturas ampliadas, feitas por `tools/arte.py`. É a única arte do jogo que vai inteira; o resto é só diferença. Por isso o programa passou de 14 para 104 MB.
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
- O pacote leva `LIB\ED4OP1.ovl`: 12,83 MB (6.996 KB comprimido; limite da DLL `16 << 20` = 16 MB em `runtime/ed4/src/movie.cpp:216`). O filme fica o original da pessoa.
- Os 6 quadros sobre pintura em movimento usam reconstrução temporal de placa limpa (rastreamento subpixel por fase FFT: pan nos cartões 1–5 e zoom no cartão 6 + correspondência Poisson por quadro + faixas horizontais separadas, passos `4,4,4,4,4,3`), sem manchas atrás das letras.
- Com logotipo escolhido, leva também `LIB\ED4OP2.ovl`: 6,6 MB, cerca de 0,98 MB comprimido.
- A DLL desenha os dez textos sobre o filme durante a execução. Formato e conta: `runtime/ed4/src/movie_words.h` e seção 2.6 de `docs/modernizacao_ed4.md`.
- Gerador: `python -X utf8 tools/legenda_filme.py SAIDA.ovl` (precisa de ffmpeg). `tools/pacote.py` roda sozinho, depois de `tools/junta.py`; com `--pronto`, usa o que estiver em `work/teste/ed4_saida/LIB/`.
- Fonte e logotipo: `traducao/escolha.json`, gravado por `tools/imagens_finais.py`. Rodar esse e empacotar de novo basta. Textos e lugares: `tools/desenha_filme.py`.
- Arquivo `.avi` em `work/teste/ed4_saida` nunca entra no pacote.
- O `.ovl` guarda o tamanho do filme original (58,2 MB). Com outro filme no lugar, a DLL não desenha nada e anota no registro.
- Caminhos recusados: o filme inteiro em inglês dava 27,5 MB de diferença; guardar o fundo limpo quadro a quadro em passo 1 ou 2 passava do limite de 16 MB (40,5 MB no passo 2).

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
