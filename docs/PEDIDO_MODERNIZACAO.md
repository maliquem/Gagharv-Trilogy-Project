# Pedido: modernização da trilogia (ed3, ed4, ed5)
Estado (2026-12-22): fase 1 (base comum) em andamento.
Próximo passo: fase 1; depois um agente por jogo na fase 2.
Ler antes: `docs/PLANO.md` inteiro.

## 1. Régua
- `C:\src\Sword and Fairy Project\docs\EXIGENCIAS.md`, itens A1 a G3, vale inteira (só leitura). Os três jogos são 2D.
- A5, D3 e D4: decididos também para a trilogia (`docs/PLANO.md`, seção 4).
- Tabela em `docs/modernizacao_<slug>.md`: `item | sim, não, não provado, não se aplica | prova`. "Sim" só com foto, medida ou teste. "Não se aplica" só com motivo medido. Ninguém corta item por conta própria.
- B1 a B4 e B6 (desempenho) e janela visível: não medir; deixar "não provado, aguarda OK dela".

## 2. Base
- `C:\src\The War on Genesis Project\runtime\common` (DirectDraw para D3D11, menu, controle, CRT, cor, texto em HD) e `runtime\wog3p1`: copiar para cá o que servir, nunca alterar lá. Ler `docs/modernizacao_wog3p2.md` de lá.
- `tools\play.py`, `mute.py`, `live.sh`, `sheet.py` de lá: abrem o jogo em área de trabalho invisível e muda, mandam teclas e fotografam.
- `runtime/common/` daqui serve aos três jogos: o que é comum entra uma vez só. `runtime/<slug>/` só tem o que é do jogo.

## 3. Fase 1: base comum (um agente)
1. `runtime/common/` e `runtime/ed3`, `ed4`, `ed5`: cada jogo compila a sua DLL. O executável original não muda no disco.
2. `tools/play.py`: abre os três escondidos e mudos, manda teclas, fotografa.
3. Disco: a DLL responde ao jogo que o DVD está na unidade e aponta para `work/discs/<slug>` (no jogo instalado, uma pasta escolhida). O código de conferência do jogo continua inteiro e lê o arquivo verdadeiro.
4. Os três jogos chegam ao título, começam um jogo novo e mostram a primeira fala, com foto em 1920x1080, 2560x1440 e 3840x2160 simuladas.
5. Saves e registro: o jogo de teste não grava nas pastas nem no registro dela; a DLL responde.
6. `docs/modernizacao_<slug>.md` dos três: o que foi medido (resolução, bits, laço, trava de velocidade, camadas, área de mapa desenhada) e o plano da fase 2, com a dificuldade de cada item da régua.

## 4. Regras
- Escrever só em `runtime/`, `tools/play.py`, `tools/mute.py`, `tools/live.sh`, `tools/sheet.py`, `docs/modernizacao_*`, `work/dev/<slug>/` (cópia própria de `work/game/<slug>/`) e `work/tmp/runtime/`. Nunca em `Jogos/`, `work/discs/`, `work/game/`, `traducao/`, `tools/<slug>/`, `docs/formatos/`.
- Jogo e compilação só pela fila: `node C:/src/agy-toolkit/modules/recomp-lab/bin/fila-exec.mjs --peso 1 --nome <slug> --tipo Teste|Build -- <comando>`. Nunca fila dentro de fila, nunca `--prioridade`. Compilar com `-j 2`. Não editar fonte durante a compilação.
- Jogo sempre em área de trabalho invisível e mudo (autorizado por ela, 2026-12-22). Sem tomar foco, mouse nem teclado. Encerrar só pelo PID que você abriu.
- Compilador: `C:/Users/Jael/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin` (mingw clang, 32 bits). Não baixar nem instalar nada.
- Não mudar resolução, DPI, som, energia nem outra configuração do Windows dela.
- Endereço de código: conferir os bytes esperados antes de escrever; se não baterem, a DLL não mexe em nada e o jogo abre normal.
- Temporários só em `work/tmp/runtime/`, com caminho completo.
- Código mínimo, no estilo da base. Sem dependência nova. Comentário só do porquê. Não commitar.
- Medir antes de afirmar. Dizer o que foi visto em foto e o que não foi testado. Fotos não entram no relatório.

## 5. Fase 2: camadas
Estado (2026-12-22): prontas no ed3 (`runtime/ed3/src/layers.cpp`, `docs/modernizacao_ed3.md` seção 2.1). Próximo passo: ed4 e ed5.
- O jogo preenche `Game.owners` (`runtime/common/host.h`): `owner` = 1 byte por ponto (0 sprite ou desconhecido, 1 cenário, 2 interface); `scenery` = BGRA 640x480 do mapa sem personagens. Devolver `false` quando não souber: sai a imagem de fábrica.
- Sem `owners`, o menu não mostra os filtros. Ele só é chamado com algum filtro ligado e o CRT desligado.
- A base já tem menu, configuração, filtros e autoteste. `surface_points()` lê uma imagem do jogo sem travar; só chamar na linha de execução do jogo.
- Cada jogo precisa achar: a lista do mapa antes dos personagens, a rotina de janela e a imagem da moldura. Conferir os bytes de cada endereço em `recognize`.
- ed5 (8 bits): cores por `g_frameColors`, como no ed3. O método do ed3 (refazer o mapa e comparar com a tela) deve servir; não medido.
- ed4 (16 bits, DLLs): sem paleta, então converter o ponto direto para BGRA; os endereços são relativos à base de cada DLL. Não medido.
- Prova: `GAG_LAYERS=1` no `play.py` e comparar `nome.png` com `nome.plain.png`: ponto de sprite não pode mudar.
- Distribuição: incluir `runtime/common/LICENSE-FSR1.txt`.

## 6. Fase 2: texto em HD e salvamento rápido
Estado (2026-12-22): prontos no ed3 (`runtime/ed3/src/text.cpp` e `quick.cpp`; `docs/modernizacao_ed3.md`, seções 2.2 a 2.4). Próximo passo: ed4 e ed5.
- Nada do que segue é obrigatório para compilar: campo vazio = o menu não mostra a opção e o jogo fica como está.

Texto (`runtime/common/hd_text.h`):
- `Game.text`: tamanho (`em`) e linha de base (`baseline`) da letra nova, em pontos do jogo. A fonte vem da configuração; não fixar no código.
- Achar a rotina que escreve um texto e a que escreve uma letra. Trocar as chamadas por funções próprias; conferir cada uma em `recognize`.
- Por texto: `hd::begin(alinhamento, resto da linha, limite direito)`, as letras, `hd::end()`.
- Por letra: `hd::before(imagem, x, y, largura, altura)`, a letra do jogo, `hd::after(imagem, letra)`. Espaço também conta.
- Alinhamento: `Flow` em fala e livro, `Columns` em lista e número, `Center` em título centralizado.
- Símbolo que fica original sobre lugar de letra: `hd::forget(x, y, largura, altura)`.
- `imagem`: início, bytes por linha e bytes por ponto (ed3 e ed5: 1; ed4: 2). Tem de ser a mesma que vai para a tela. Se o jogo escreve em outra e copia, avisar no destino da cópia.
- Letra que a fonte não tem (`hd::has_letter`): não avisar; ela fica como o jogo a desenhou.
- ed4, 16 bits: `compose` já lê 2 bytes por ponto; nunca rodou com um jogo.
- Prova: `GAG_LAYERS=1` deixa `nome.raw.png` (letra original) para comparar com `nome.png`.

Linhas de execução:
- No ed4 a janela e o desenho são linhas diferentes. O que o menu e o quadro dividem fica sob `g_screen` (`host.cpp`); as funções de `host.h` já travam.
- `hd::` e as rotinas do jogo: só na linha do desenho.

Histórico de falas (`runtime/common/host.h`):
- `Game.history = true`; `said_by(nome)` no começo de cada fala (vazio = narração) e `said(texto)` conforme aparece. Troca de linha = `said(L" ")`.
- Não registrar explicação de item, de tática nem texto de menu.

Salvamento rápido (`runtime/common/host.h`):
- `actions.h`: ações `quick_save` e `quick_load`, com teclas que o jogo não usa (ed3: F5 e F9). Conferir em cada jogo.
- Chamar `quick_asked()` só no ponto em que o jogo aceita abrir o menu do campo. A resposta vem uma vez; sem resposta em 500 ms a base avisa que não dá.
- Gravar com `replace_file()` (arquivo novo e depois a troca), num nome que o jogo não abre. Conferir tamanho e soma ao ler.
- Avisar com `show_notice()`, em inglês e curto.
- Carregar pela mesma sequência do menu do jogo. Se ela terminar em exceção, não deixar objeto C++ vivo na função.
- Prova: comparar com um save feito pelo menu no mesmo lugar.

## 7. Fase 2: acelerar, salvamento automático, foto, tema e perfis
Estado (2026-12-23): prontos no ed3 (`docs/modernizacao_ed3.md`, seções 2.6 a 2.11). Próximo passo: ed4 e ed5.
- Tudo é campo opcional de `Game` (`runtime/common/host.h`). Vazio = o menu não mostra a opção e o jogo fica como está.
- Já valem nos três, sem código do jogo: perfis, tubos de CRT e ajustes de cor.

Acelerar:
- `actions.h`: ação `speed` (ed3: Tab e RB). Conferir se o jogo não usa a tecla.
- `Game.may_hurry()`: verdadeiro só em batalha e fala (decisão dela, D4: "sem mexer em história, vídeo e música"). Falso em cena sem fala, andar, menu, lista e escolha.
- A base acelera `timeGetTime`. Conferir com que relógio o jogo anda e com que relógio toca a música; se for o mesmo, este método não serve.
- Direção segurada pode pular o laço de sempre: medir andando com a tecla presa (no ed3 chegou a 2,5x).
- Prova: comparar o relógio do jogo com o de parede em cada tela.

Salvamento automático:
- `Game.save_folder`: a pasta dos saves, com barra no fim.
- Na troca de mapa, no ponto em que o jogo permite gravar: `autosave(lugar, estado, tamanho)`. A gravação corre em outra linha.
- Carregar: `ask_quick` avisa com `Quick::Auto`; usar a mesma rotina do carregamento rápido.
- Conferir que o jogo não lista nem abre `GAGAUTO*.DAT`.

Foto:
- `actions.h`: ações `photo` e `photo_clean`. A primeira não precisa de mais nada.
- `Game.without_interface(bgra, parte)`: preenche 640x480 com mapa e personagens e diz que parte vale. Falso quando não souber. Depende das camadas (seção 5).

Tema:
- `Game.theme(MenuTheme&)`: chamado a cada abertura do menu. Imagens lidas da memória ou dos arquivos instalados do jogo, nunca do repositório.
- Falso quando a imagem não está pronta ou a tela está escura.
- Fotografar em 640x480, 1920x1080 e 3840x2160, com todas as páginas.

Som (volumes e silêncio atrás de outras janelas):
- Código em `runtime/common/sound.cpp`: responde a `DirectSoundCreate`, `CreateSoundBuffer`, `DuplicateSoundBuffer` e `SetVolume`. O jogo continua lendo o volume que ele mesmo pediu.
- `Game.music(flags, bytes)`: diz se um buffer do DirectSound é música. Vazio = sem página "Sound" e o som passa direto.
- ed3: música = buffer sem DSBCAPS_STATIC. Conferir no registro: tem de haver uma linha "Sound: music" por música, não uma por efeito.
- ed5 (ligado em 2026-12-23, medido): importa `DirectSoundCreate` no exe, então basta `Game.music`. Lido no exe: 0x4256BA e 0x425BB2 pedem flags 0xE2 (efeito) e 0x4016F6 pede 0x100E0 (fluxo); a regra do ed3 deve servir. A música em MIDI (`midiStreamOpen`) já segue o volume.
- ed4 (não ligado): o DirectSound vem de `DXSDEV.DLL`, importado por número; `hook_imports` já o alcança. Lá um buffer pede flags 0x180, sem DSBCAPS_STATIC: a regra do ed3 não serve, usar o tamanho ou outro sinal. A música em MIDI sai por `mciSendCommand` (`MIDIDEV.DLL`) e não segue o volume: usar o BGMVolume do jogo.
- Faixa de CD e vídeo por `mciSendCommand` não seguem o volume em nenhum jogo.
- `skip_frame(true)`: o próximo quadro não é mostrado, porque outro vem logo atrás. Usado pelo Smooth motion do ed3.

Rótulos que são imagem:
- `Game.labels(...)`: só com texto em HD. Tira do quadro e devolve a letra nova. Conferir ponto a ponto se o rótulo está mesmo na tela antes de apagar.
