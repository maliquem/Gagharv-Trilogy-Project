# Diagnóstico v2 — ED5 (Cagesong of the Ocean)
- Serve para: triagem Fase 0 0-token e plano de ataque Fase 1/2/3 de `traducao/ed5`.
- Estado: 100% alinhado (`1.247/1.247` cenas, `33.283` linhas), Bíblia 100% preenchida (`539` vozes), glossário 100% travado (`1.900` termos), `backup_v1/` SHA-256 ativo.
- Próximo passo: Fase 1 (18 cenas de comédia/trocadilhos/verso/vozes), Fase 2 (1 ASCII `\u3000` + 72 contrações + 1 numérico + 1 callback + 2 glossário + 10 mania + 2 órfãs manuais + DP reflow), Fase 3 (26 cenas disjuntas `R2`/anti-voice-bleed).

## 1. Números Medidos
- Triagem `triage_legacy`: `R1 = 1.242`, `R2 = 5` (`c0_m054_15`, `c0_m104_08`, `c2_m064_18`, `c2_m064_19`, `c3_m222_12`), `R3 = 0`.
- Erros duros `lote.py confere`: `1` (`c0_m056_01_017`: resíduo `\u3000` fora do ASCII).

## 2. Falsos Positivos Estruturais Descartados
| Regra | Bruto / Digest | Reais | Causa do Falso Positivo |
|---|---:|---:|---|
| `VWF_REAL_HARD_OVERFLOWS` | 0 | 0 | 0 estouros acima de 384px. |
| `VOICE_CONTRACTION_VIOLATION` | 104 | 72 | 32 intencionais: Aria (`Few` + canção `c9_m161`), Duor privado/morte, Breger morrendo `c5_m197_02`, Jan `c8_m295`, possessivo `Luzark I's`. |
| `NUMERIC_DIVERGENCE` | 232 / 29 | 1 | 28 numerais por extenso e expressões idiomáticas (`万`, `千`, meses). |
| `CALLBACK_ECHO_DIVERGENCE` | 85 | 1 | 84 títulos de ato, quebras `/` vs `{N}` e variantes documentadas. |
| `GLOSSARY_DIVERGENCE` | 5.840 / 553 | 2 | Termos curtos de item/UI, pronomes anafóricos e `Jump` como verbo comum. |
| `LOTE_CONFERE_WARNINGS` | 293 | 10 | ~275 heurísticas de paginação automática de `insert.py` e 8 expressões naturais. |
| `VWF_MANUAL_BREAK_ORPHANS` | 43 | 2 | 41 menus de debug, tabelas de blackjack, balões estreitos `c9_m161` e carta rasgada. |
| `monotony_alerts` | 4 | 0 | `ジャン` (latidos) e `リック` (guinchos) intencionais. |

## 3. Alvos Acionáveis — Fase 1 (18 Cenas: Comédia, Trocadilhos, Verso e Vozes)
- Abertura/Trupe McBain (4): `c0_m024_02` (corda + `Amateur!`), `c0_m002_07`, `c0_m002_13` (Granny Zira surda), `c5_m125_08` (falso fazendeiro).
- Trocadilhos/Farsa (8): `c0_m058_17` (`Mister Bleater` shitsuji/hitsuji), `c1_m004_02` (kamo/beijo errado), `c1_m034_04` (Nutcracker), `c1_m035_07` (espirros), `c3_m206_03` (`Can't-ata`), `c5_m125_03` (`victuals`), `c6_m233_01` (Thomas & Ramon `catch/fit in eye`), `c9_m231_08` (paródia de bar `ロ`/`口`).
- Personagens/Verso (6): `c1_m023_07` (Shao & Rachel), `c1_m032_02` (nome do Rick), `c0_m054_05` (pregão rimado da padaria), `c0_m232_04` (Kanak/Una), `c2_m173_04` (Eaton/Cyrano), `c2_m182_01` (Roland bêbado chamando Forte de `Forty`).

## 4. Alvos Acionáveis — Fase 2 (Determinístico + Glossário + Refluxo Sintático)
- ASCII (1): remover `{N}{N}\u3000{N}` residual em `c0_m056_01_017`.
- Numérico (1): `c0_m240_01_003` (`816 milo` -> `863 milo`).
- Callback (1): `c1_m004_19_035` (restaurar `cb_opera_035`: `the sun in black flame we have sunk deep in the earth;`).
- Glossário (2): `c0_m104_07_015` (+ `_012`, `_014`: `elevated aqueduct`), `c4_m111_01_002` (`the resonance stone`).
- Contrações proibidas (72 linhas): Balthazar (29), Breger pré-mutação (21), Egul (10), Mordomo de Brion (7), Rainha Melvir (2), Zwell (2), Levas XIII (1).
- Tics `MANIA` (10 linhas): `c1_m037_07_004`, `c1_m037_06_012`, `c0_m054_04_001`, `c3_m201_03_013`, `c0_m208_03_010`, `c0_m208_04_004`, `c3_m079_04_033`, `c6_m270_04_023`, `c3_m204_02_001`, `c7_m143_02_028`.
- Quebras manuais órfãs (2 linhas): `c2_m148_05_016`, `c7_m146_01_032`.
- Refluxo `wrap_syntactic_dp`: `4.474` linhas sem `{N}` manual elegíveis no empacotador sem aumentar páginas.

## 5. Alvos Acionáveis — Fase 3 (26 Cenas Disjuntas: R2, Mania e Anti-Voice-Bleed)
- `R2` (5): `c0_m054_15`, `c0_m104_08`, `c2_m064_18`, `c2_m064_19`, `c3_m222_12`.
- `crutch_mania` (9): `c0_m039_03`, `c5_m125_05`, `c3_m198_01`, `c5_m256_01`, `c0_m268_01`, `c7_m138_02`, `c7_m143_08`, `c6_m234_02`, `c1_m037_08`.
- `voice_bleed` (12): `c3_m087_02`, `c3_m217_02`, `c4_m245_01`, `c4_m250_03`, `c5_m196_07`, `c6_m257_09`, `c2_m179_03`, `c2_m173_01`, `c6_m132_09`, `c6_m013_01` (sincronizar duplicata `c0_m267`), `c2_m291_01`, `c3_m201_03`.
