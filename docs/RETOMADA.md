# Retomada (para o Antigravity ou qualquer modelo)
- Serve para: continuar este projeto sem as conversas antigas.
- Estado (2026-12-24): III, IV e V traduzidos para o inglês e modernizados; pinturas em alta nos três; instalador único.
- Próximo passo: acrescentar as pinturas do Gemini quando chegarem (seção 2). Depois, a moldura nas laterais (pedido dela, 2026-12-24) e as decisões dela, as duas em `docs/PLANO.md`.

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

## 2. Pinturas do Gemini (faltam 36 do III e 34 do V, das quais 4 não entram: `docs/arte_ampliada.md`, seção 4)
1. Conferir se os PNG estão em `C:/src/Arte 2D para upscale/Legend of Heroes <III ou V>/ampliadas/`, com o caminho e o nome que têm em `ampliadas_janai/`.
2. Se `work/teste/<jogo>` não existir (apagada em 2026-12-24): seção 2.1.
3. `python -X utf8 tools/arte.py ed3 ed5`. Tem de terminar sem avisos.
4. Jogo já instalado: copiar `work/arte/<jogo>/GAGART.DAT` por cima do que está ao lado do programa do jogo.
5. Instalador: `python -X utf8 tools/pacote.py ed4`, depois `python -X utf8 tools/pacote.py --pronto ed3 ed5`, e `python -X utf8 tests/instalador.py <jogo> basico`. O programa só leva os jogos com zip em `work/tmp/instalador`, apagada em 2026-12-24: sem o ed4 aqui, o IV fica de fora.
6. Entrega: copiar o instalador novo de `dist/` por cima do que está em `D:/Jogos Modernizados/<jogo>/Mod/`, abrir e escolher a pasta `Jogo completo`: "Instalar / Atualizar". Os saves ficam.

Chegaram em 2026-12-24 e ainda não estão nos jogos: 15 PNG no III e 23 no V em `ampliadas/` (contados; um deles já estava). No III, `arte.py` recusou dois: `DT13_1037` (pior pedaço 68) e `DT14_0102` (pior pedaço 78). Olhar os dois antes de tudo. Os do V não foram testados.

## 2.1 Refazer as pastas de trabalho a partir de `Jogos/`
Para cada jogo, na raiz do projeto, pela fila (exemplo do III; trocar `ed3` e o nome do ISO):
1. `7z x "-owork/discs/ed3" "-x!DIRECTX" "Jogos/The Legend of Heroes III - The White Witch.iso"`
2. `python -X utf8 -I tools/install.py ed3`
3. Criar `work/teste` e copiar `work/game/ed3` para `work/teste/ed3`. Sem isso, `junta.py` falha.
4. `python -X utf8 tools/junta.py ed3`
- Espaço: cerca de 6,5 GB por jogo. O `junta.py` do V levou 21 min em 2026-12-23.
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
