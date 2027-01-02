# Diagnóstico v2 — ED4 (A Tear of Vermilion)
- Serve para: triagem Fase 0 0-token e plano de ataque Fase 1/2/3 de `traducao/ed4`.
- Estado: 100% alinhado (`1.015/1.015` cenas, `28.842` linhas), Bíblia 100% preenchida (`354` vozes), glossário 100% travado (`1.666` termos), `backup_v1/` SHA-256 ativo.
- Próximo passo: Fase 1 (16 cenas de comédia/trocadilhos/poesia/vozes), Fase 2 (10 contrações + 3 glossário + 2 tradutês duros + 5 mania + 3 órfãs manuais + DP reflow), Fase 3 (24 cenas disjuntas `R2`/anti-voice-bleed).

## 1. Números Medidos
- Triagem `triage_legacy`: `R1 = 1.011`, `R2 = 4` (`1_003_TN05100_16`, `1_026_TN26000_02`, `1_031_TN34000_02`, `1_272_TN45001_12`), `R3 = 0`.
- Erros duros `lote.py confere`: `0`.
- Erros duros `text_lint`: `2` `WOODEN_TRANSLATIONESE` (`1_003_TN05100_16_014`, `1_026_TN26000_02_004`: `'Thank you for your hard work.'`).

## 2. Falsos Positivos Estruturais Descartados
| Regra | Bruto / Digest | Reais | Causa do Falso Positivo |
|---|---:|---:|---|
| `VWF_REAL_HARD_OVERFLOWS` | 1 | 0 | `nomes_045` (`{C2}{MAGIA}{MAGIA}{MAGIA}`) é passthrough de etiqueta de controle (`source == target`). |
| `NUMERIC_DIVERGENCE` | 153 / 30 | 0 | Numerais por extenso, expressões (`千切り`, `百薬の長`, `百年目`), dígitos circulados `①..⑧` e `十賢老`. |
| `CALLBACK_ECHO_DIVERGENCE` | 117 | 0 | `/` vs `{N}`, versos em múltiplas linhas, variantes por falante (Nephthys, espíritos, Rael) e `ゴロゴロ`. |
| `VOICE_CONTRACTION_VIOLATION` | 26 | 10 | 13 falas de `アバリス大神官` pós-colapso intencionais (`biblia.json`), 2 de `ボルゲイド` em fúria e 1 de `ディアナ` em `cb_song1`. |
| `VWF_MANUAL_BREAK_ORPHANS` | 8 | 3 | 5 quebras limpas em vírgula ou sintagma completo. |
| `GLOSSARY_DIVERGENCE` | 4.554 / 407 | 3 | Abreviações de UI (`itens_219`, `lugares_111`, `9_menu_teste_*`), substantivos genéricos e `行者` em `旅行者`. |
| `LOTE_CONFERE_WARNINGS` | 16 | 5 | 4 alinhamentos `exe_ed4_xp_*` intencionais e 7 expressões naturais em contexto. |
| `monotony_alerts` | 2 | 0 | `いねむり少女` (`Zzz...`) e `ミーファ` (`Myuu...`) são onomatopeias de personagem. |

## 3. Alvos Acionáveis — Fase 1 (16 Cenas: Comédia, Trocadilhos, Poesia e Vozes)
- Trocadilhos/Farsa (3): `1_002_TN05000_12` (Calamus + Jamaney), `1_030_TN33000_09` (itens cômicos do mercador suspeito), `1_030_TN33000_10` (manto invisível + Aimel literal).
- Poesia/Canções (3): `1_005_TN05210_08` (Saphy Vol. 8 + poema da biblioteca), `1_007_TN05400_01` (canção de Phildin + balada dos Dois Falcões), `1_015_TN12000_10` (Spring Breeze Rondo).
- Comédia/Voz-chave (10): `1_004_TN05200_05`, `1_012_TN09000_08`, `1_030_TN33000_14`, `1_031_TN34000_04` (Roland vs Conrod + piada `Rolan`/`Roland`), `1_034_TN37000_01`, `1_040_TN42000_13` (Diana & Gawain), `1_041_TN44000_02`, `1_063_TN25000_04` (Prof. Magot bêbado vs Eleanor), `2_098_TN34005_02` (Lucias vs Roland), `2_106_TN25005_02` (casamenteira vs Lucias/Eleanor/Avin/Lutice).

## 4. Alvos Acionáveis — Fase 2 (Determinístico + Glossário + Refluxo Sintático)
- Contrações proibidas (10 linhas): `賢者ガウェイン` (`1_043_TN46000_06_032`, `1_048_TN54000_02_017`, `1_048_TN54000_05_009`, `1_215_CV17000_01_001,030`, `1_220_RD35000_01_001`, `1_272_TN45001_05_025`, `1_384_TN54100_01_013`, `2_162_TN06005_02_038`), `最高導師クロワール` (`1_272_TN45001_12_006`).
- Glossário (3 linhas): `2_111_RD11005_01_004` (`the great chasm` -> `the Great Canyon`), `1_023_TN15000_03_026` (`Master Esperius` -> `Mentor Esperius`), `itens_101` (restaurar `of Brizack`).
- Tradutês/Mania (7 linhas, coordenadas com Fase 3): `1_003_TN05100_16_014`, `1_026_TN26000_02_004`, `1_023_TN15000_09_025,029`, `2_097_TN33015_01_004,019,025`.
- Quebras manuais órfãs (3 linhas): `1_022_TN14000_02_036`, `1_063_TN25000_12_005`, `2_106_TN25005_07_005`.
- Refluxo `wrap_syntactic_dp`: `2.637` linhas sem `{N}` manual elegíveis no empacotador sem aumentar páginas.

## 5. Alvos Acionáveis — Fase 3 (24 Cenas Disjuntas: R2, Mania e Anti-Voice-Bleed)
- `R2` (4): `1_003_TN05100_16`, `1_026_TN26000_02`, `1_031_TN34000_02`, `1_272_TN45001_12`.
- `crutch_mania` (9): `2_097_TN33015_01`, `1_023_TN15000_09`, `0_059_OP00000_01`, `1_366_TN12001_01`, `1_017_TN13000_16`, `1_040_TN42000_21`, `1_155_TN24001_01`, `2_129_TN15005_05`, `1_368_EV05100_03`.
- `voice_bleed` (11): `1_002_TN05000_02`, `1_043_TN46000_02`, `2_131_TN55005_03`, `1_031_TN34000_11`, `1_177_RD12000_03`, `2_125_TN13005_08`, `1_064_TN26010_01`, `1_068_TN28010_08`, `1_043_TN46000_09`, `2_375_TN07105_03`, `1_049_TN48100_05`.
