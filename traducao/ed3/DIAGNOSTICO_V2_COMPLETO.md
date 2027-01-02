# Diagnóstico v2 — ED3 (The White Witch)
- Serve para: triagem Fase 0 0-token e plano de ataque Fase 1/2/3 de `traducao/ed3`.
- Estado: 100% alinhado (`843/843` cenas, `19.217` linhas), Bíblia 100% preenchida (`441` vozes), glossário 100% travado (`1.378` termos), `backup_v1/` SHA-256 ativo.
- Próximo passo: Fase 1 (15 cenas de trocadilhos/canções/comédia), Fase 2 (28 contrações + 2 glossário + 2 órfãs manuais + DP reflow), Fase 3 (21 cenas disjuntas `R2`/anti-voice-bleed).

## 1. Números Medidos
- Triagem `triage_legacy`: `R1 = 840`, `R2 = 3` (`c2_026_ev01`, `c4_046_ev02`, `c4_047_ev01`), `R3 = 0`.
- Erros duros `lote.py confere`: `0`.
- Anacronismos/slop proibidos: `0`; nomes banidos (`Garga`, `Lagpic`, `Trova`, `Lebas`): `0`; callback `ニヨイ -> smeel`: `11/11` íntegro.

## 2. Falsos Positivos Estruturais Descartados
| Regra | Bruto / Digest | Reais | Causa do Falso Positivo |
|---|---:|---:|---|
| `VWF_REAL_HARD_OVERFLOWS` | 26 | 0 | `{N}` final do original removido por `tools/ed3/insert.py::fit()` antes de `wrap()`; `max_line_px <= max_px`. |
| `NUMERIC_DIVERGENCE` | 104 / 18 | 0 | Numerais por extenso (`ten`, `twenty`, `ten thousandth`) e expressões idiomáticas (`百発百中`, `万物`, `千秋`). |
| `CALLBACK_ECHO_DIVERGENCE` | 35 | 0 | Quebras entre caixas, `{N}` interno, `よろしい` comum ou variação sintática legítima. |
| `LOTE_CONFERE_WARNINGS` | 2 | 0 | `x_menu02_014` (`Normal`) e `x_status01_015` (`Accessory`) conferidos 1:1 com os slots de menu. |
| `GLOSSARY_DIVERGENCE` | 2.702 / 276 | 2 | Termos de 1-2 kanji de `ed4`/`ed5` (`人`, `風`, `水`), flexões (`witch`/`pilgrim`) e rótulos curtos `rotulos.tsv`. |

## 3. Alvos Acionáveis — Fase 1 (15 Cenas: Trocadilhos, Canções, Comédia e Vozes)
- Trocadilhos (9): `c6_065_ev` (Nadje/not-je), `c6_097_ev03` (分別/pedestal), `c6_097_np02` (freezer), `c4_078_np01` (karataru), `c4_045_np` + `c4_046_np_003` (lettuce), `c4_047_np01` (sage/stage), `c2_002_ev02` (Ahhh-bal tea), `c2_048_ev01` (kitha-RAH), `c6_008_ev` (placa milo).
- Canções/Poesia (3): `c6_097_ev01` (paródias enka/hula), `c0_066_np01` (canção alegre de Garton vs `cb_sailor_song`), `c0_068_np` (canção triste de Garton vs `cb_old_scar`).
- Comédia/Voz-chave (3): `c6_076_np` (expressão da múmia de Badatt + Julio literal), `c1_054_tx01` (Chris vs Alf faminto em Citta), `c3_055_ev02` (Goose & Shara com restos da comida da Chris).

## 4. Alvos Acionáveis — Fase 2 (Determinístico + Glossário + Refluxo Sintático)
- Contrações proibidas (`VOICE_CONTRACTION_VIOLATION`, 28 linhas): `ルング` (`c4_099_np_005`), `グリック` (`c4_099_np_008,010,013,015,016`), `ブリット隊長` (`c8_013_ev_001,002,006`, `c8_014_ev02_001`), `オルドスの神官` (`c4_097_np02_033,034`), `ジョアンナ` (`c7_016_ev_003`, `c7_023_ev01_035`, `c7_023_ev03_007`, `c7_041_np01_018,020,022,023`, `c8_026_ev01_023`), `神官長レゾン` (`c4_103_np_018,022`), `シフールの賢者` (`c4_041_ev_015,016`, `c4_041_np01_022`, `c4_047_ev01_003`, `c4_047_np02_003`), `モリスン` (`c4_059_ev_003`).
- Glossário (2 linhas): `c4_049_np01_008` (`tower` -> `watchtower`), `c1_013_np02_011` (`Thank you, sir.` -> `Thank you, Old Kevin.`).
- Quebras manuais órfãs (2 linhas): `c0_071_np02_006`, `c5_105_ev03_001`.
- Refluxo `wrap_syntactic_dp`: `2.526` linhas sem `{N}` manual elegíveis no empacotador sem aumentar páginas (excluídas `polished_locked_ids.json`, 297 versos/puzzles, 53 placas, 414 pausas dramáticas e 135 UI).

## 5. Alvos Acionáveis — Fase 3 (21 Cenas Disjuntas: R2, Muletas e Anti-Voice-Bleed)
- `R2` + muletas (3): `c2_026_ev01`, `c4_046_ev02`, `c4_047_ev01`.
- Monotonia/clusters (3): `c7_012_ev`, `c7_012_np01` (Alice MATTR-100=0.36 + Delpo), `c3_037_ev02` (Anne/Amdera).
- Contraste de voz Alf/Alfred/Morrison/Sage/Giorno/Levas (8): `c2_083_ev01`, `c2_083_ev02`, `c2_090_ev`, `c4_020_ev02`, `c4_041_ev`, `c3_054_ev02`, `c8_025_ev`, `c8_080_ev01`.
- Contraste de voz Urgit/Badatt/Kandata/Pasha/Stella (4): `c6_075_ev03`, `c6_078_ev02`, `c6_080_ev01`, `c6_071_ev01`.
- Contraste de voz Eneton/Troba/Magisa (3): `c5_087_ev01`, `c2_050_ev`, `c3_060_ev02`.
