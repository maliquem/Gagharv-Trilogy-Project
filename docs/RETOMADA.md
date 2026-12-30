# Retomada (para o Antigravity ou qualquer modelo)
- Serve para: continuar este projeto sem as conversas antigas.
- Estado (2026-12-26): III, IV e V traduzidos para o inglês e modernizados; pinturas em alta nos três; instalador único.
- Pinturas do Gemini: 34 no III e 27 no V, nos jogos do D: e no instalador (OK dela, 2026-12-25 e 26). `/verify` certo nos três; instalador daquele dia, sha256 af1525f2.... Os jogos não foram abertos a partir do D: (recado da sessão coordenadora: ela testa pelo Antigravity).
  - As duas últimas (III `DT13_0828`, V `DT07_sc02c4`) entraram no D: em 2026-12-26, 08:21. Conferidas só na imagem, não dentro do jogo.
  - `work/teste/ed3` e `ed5`: opções de fábrica, `DISC/` por ligação física com `work/discs`. Abertas de verdade, usam os mesmos saves do jogo do D:.
  - Guardados em `work/guardado/`: `instalador_antes_das_pinturas`, `instalador_primeira_leva`, `instalador_segunda_leva` (sem as duas últimas), `entrega_primeira_leva` e `entrega_segunda_leva` (arquivos trocados no D: em cada vez); `instalador_terceira_leva` e `entrega_terceira_leva` são os de antes das molduras.
  - Os saves ficam em `<pasta da pessoa>\Application Data\FALCOM` (`host.cpp::GetUserPath`). No PC dela é uma pasta de verdade, não o atalho para `AppData\Roaming`. O manual corrigido já está no D:, nos três jogos.
  - Primeira leva, vista na tela em 1920x1080 (parte da abertura do V também em 2560x1440 e 3840x2160), menos a III `DT14_0444` (nenhum atalho chega lá). Antes e depois: `work/entrega/pinturas_III.jpg` e `pinturas_V.jpg`.
  - Segunda leva (19 do III, 5 do V), vista na tela em 1920x1080, menos a V `DT07_sc03_03`. Antes e depois: `pinturas_III_2.jpg` e `pinturas_V_2.jpg`.
- Molduras nas laterais: no D: e no instalador (sha256 f3caf557..., 104 MB) desde 2026-12-27, ligadas de fábrica (OK dela). `docs/PLANO.md`, "Moldura nas laterais".
- Revisão literária/poética + vídeo ED4OP1 (2026-12-28): 3.012 falas (1.187 cenas) e 71 telas poéticas/aberturas revisadas nos três jogos via GameTrans (motivos unificados na trilogia, 0 erros de lint, 0 avisos `cobertas` no V); `ED4OP1.ovl` refeito com placa limpa temporal + Poisson (12,83 MB / 6.996 KB comprimido, dentro do teto de 16 MB da DLL).
- Pacote de modernização 60/90/120 FPS + títulos unificados + CRT na pixel art + FluidSynth SoundFont + ponteiros HD + efeitos sonoros unificados + Turbo 6× separado (2026-12-29): modo 60/90/120 FPS nos três; Turbo até 6× em qualquer situação com velocidades independentes para batalhas (`fast_speed_battle`) e resto/mapa/diálogos/cutscenes (`fast_speed_field`), além dos controles remapeáveis `Turbo +` (`=`) e `Turbo -` (`-`) com aviso na tela; mouse em pixels nativos sem puxões automáticos (`Hook_SetCursorPos` + `Hook_SetCursor`) e ponteiros HD inspirados no IV (`mouse_cursor.png`) em ouro/âmbar (III), ouro/safira (IV) e prata/azul (V) substituindo os ponteiros antigos em mapa, menus internos, batalha, F1/Home e título; efeitos sonoros do V unificados no título do III/IV/V, modal Load e menu F1/Home via `ui_sfx` (lê `ED5_DT05.DAT` local em memória com fallback procedural, zero bytes do jogo no instalador); zero flash do menu antigo do III na entrada, Load e Exit (`g_suppressOldTitle`); menu F1/Home e modal Load cacheados sem lag (chrome/DIB/fontes + textura GPU `UpdateSubresource`), `Palatino Linotype`, molduras/setas NB3, `CRT` restrito à janela de pixel art (`512×320` no III/IV, `576×352` no V, `4:3` sem moldura); telas de título 5 itens padronizadas com outpainting no III e IV, modal `Load` HD translúcido nos três jogos (III/IV/V, com proteção SEH x86 no IV) e `Option` → F1/Home com `BGM device`, `Sound effects`, `Message speed` (IV) e `Detail level` (III); sintetizador estático FluidSynth 2.6.4 (SF2/SF3/DLS, dormente sem threads até escolha de SoundFont, sem deadlock no `midiStreamOpen` em `headless=0`) na pasta `Soundfont` com dropdown na aba `Sound` (habilitado no modo MIDI); revisões `/analise` concluídas (`bef0a2b`). Novo instalador (117,62 MB, sha256 `0e9e3327...`) entregue no `D:\Jogos Modernizados` (`Mod` + `Jogo completo`), `/verify` OK (3/3) e abertura `headless=0` + QA visual oculto/mudo conferidos nos três jogos a partir do `D:`.
- Próximo passo: retorno dela jogando no D:, aprovação para `git push` e limpeza das worktrees temporárias.

## 1. Onde está cada coisa
| O quê | Onde |
|---|---|
| Plano, decisões dela, pendências | `docs/PLANO.md` |
| Pinturas em alta | `docs/arte_ampliada.md` |
| Instalador: montar e testar | `docs/instalador.md` |
| Cada jogo por dentro | `docs/modernizacao_ed3.md`, `_ed4.md`, `_ed5.md`; `docs/formatos/` |
| Texto em inglês | `traducao/<jogo>/en/*.tsv`; nomes em `traducao/serie/nomes.tsv` |
| Imagens com letra em inglês | `traducao/<jogo>/imagens/` e `imagens.tsv` |
| DLL do mod | `runtime/common` (comum) e `runtime/<jogo>` |
| Jogo original | `Jogos/`: só leitura, nunca apagar |

## 2. Pinturas do Gemini (o que falta: topo de `docs/arte_ampliada.md`)
1. Conferir se os PNG estão em `C:/src/Arte 2D para upscale/Legend of Heroes <III ou V>/ampliadas/`, com o caminho e o nome que têm em `ampliadas_janai/`.
2. Se `work/teste/<jogo>` não existir (o do IV foi apagado em 2026-12-24): seção 2.1.
3. `python -X utf8 tools/arte.py ed3 ed5`. Tem de terminar sem avisos.
4. Não copiar `GAGART.DAT` solto para o D:: o "Conferir" do instalador passaria a acusar o arquivo.
5. Instalador: `python -X utf8 tools/pacote.py --pronto ed3 ed5`, e `python -X utf8 tests/instalador.py <jogo> basico`. O programa só leva os jogos com zip em `work/tmp/instalador`. Sem `ed4.zip` ali e sem mudança no IV: tirar o recurso `ed4` do instalador que está no D: (`Assembly.Load` e `GetManifestResourceStream`, no PowerShell do Windows) e gravar com esse nome. Assim o IV sai idêntico, sem refazer as pastas dele.
6. Entrega, só com o OK dela: instalador `/install /quiet /game <jogo> "<pasta Jogo completo>"`, `/verify` antes e depois, e copiar o programa novo de `dist/` para as três pastas `Mod`. Os saves ficam.

Feito em 2026-12-25 com as 35 que já tinham chegado. As recusadas e o motivo: `docs/arte_ampliada.md`, seção 4.

## 2.1 Refazer as pastas de trabalho a partir de `Jogos/`
Para cada jogo, na raiz do projeto, pela fila (exemplo do III; trocar `ed3` e o nome do ISO):
1. `7z x "-owork/discs/ed3" "-x!DIRECTX" "Jogos/The Legend of Heroes III - The White Witch.iso"`
2. `python -X utf8 -I tools/install.py ed3`
3. Criar `work/teste` e copiar `work/game/ed3` para `work/teste/ed3`. Sem isso, `junta.py` falha.
4. `python -X utf8 tools/junta.py ed3`
5. Para abrir o jogo com o mod: copiar a DLL de `runtime/<jogo>/build` (`ddraw.dll`; no IV, `winmm.dll`) para `work/teste/<jogo>`, rodar `tools/arte.py <jogo>` e ligar o arquivo que só o disco tem (`GAMES`, em `tools/pacote.py`): `ln work/discs/ed3/ED3_XP/ED3_DT22.DAT work/teste/ed3/DISC/ED3_XP/`.
- Espaço: cerca de 6,5 GB por jogo. O `junta.py` do V levou 21 min em 2026-12-23 e 2 min em 2026-12-24, com a máquina mais livre.
- Provado em 2026-12-24 no III: disco, jogo, textos e arquivos em inglês iguais aos de antes, byte a byte. No IV e no V só foi provado que o ISO é igual ao que havia em `work/discs` e `work/game`.
- Os filmes do IV (`.ovl`) não vêm do `junta.py`: `tools/pacote.py ed4`, sem `--pronto`, os refaz (precisa de ffmpeg).

## 3. Compilar
- `sh runtime/build.sh ed3` (ou `ed4`, `ed5`), pela fila da máquina, um por vez. Faz tudo do zero se a pasta `build` não existir.
- Depois `runtime/<jogo>/build/self_test.exe`: tem de dizer `ok`.
- Prova da tradução: `python -X utf8 -I tools/<jogo>/insert.py --check`. O V leva mais de 5 min.

## 4. Regras que valem sempre
- Falar com ela em português simples. Só inglês no jogo; menu do mod só em inglês; manuais em português e inglês no mesmo commit.
- Letra em inglês nunca é ampliada junto com a arte. Cenário, bonecos, ícones e interface ficam em pixel.
- Nada de release, tag ou envio sem pedido dela. Nunca enviar arquivo do jogo.
- Medir desempenho ou abrir janela visível: perguntar antes.

## 5. Sem causa provada
- IV fechou sozinho duas vezes em 2026-12-22 (`docs/modernizacao_ed4.md`, seção 2.5). Não se repetiu. Se voltar, ler `gagharv_crash.log` ao lado do jogo.
