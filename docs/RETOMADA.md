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
2. Se `work/teste/<jogo>` não existir: `python -X utf8 tools/junta.py <jogo>`.
3. `python -X utf8 tools/arte.py ed3 ed5`. Tem de terminar sem avisos.
4. Jogo já instalado: copiar `work/arte/<jogo>/GAGART.DAT` por cima do que está ao lado do programa do jogo.
5. Instalador: `python -X utf8 tools/pacote.py` e `python -X utf8 tests/instalador.py <jogo> basico`.
6. Entrega: copiar o instalador novo de `dist/` por cima do que está em `D:/Jogos Modernizados/<jogo>/Mod/`, abrir e escolher a pasta `Jogo completo`: "Instalar / Atualizar". Os saves ficam.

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
