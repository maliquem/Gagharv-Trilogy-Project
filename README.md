# The Legend of Heroes: The Gagharv Trilogy — English Translation & Modernization

A complete English translation and modern PC runtime patch for Nihon Falcom's **The Gagharv Trilogy** (2007 Windows DVD editions):

- **The Legend of Heroes III: The White Witch** (*Eiyuu Densetsu III*, `Ed3_win.exe`)
- **The Legend of Heroes IV: A Tear of Vermilion** (*Eiyuu Densetsu IV*, `ED4_XP.EXE`)
- **The Legend of Heroes V: Cagesong of the Ocean** (*Eiyuu Densetsu V*, `Ed5_xp.exe`)

> **No copyrighted game files are included** in this repository or in the installer. You must supply your own legal copy (installed game, DVD, or ISO image) of the 2007 Falcom Windows DVD editions. The installer distributes only the translation, original/reconstructed enhancements, runtime proxy DLLs, and binary patches.
>
> *Instruções em português disponíveis em [`installer/LEIA-ME.txt`](installer/LEIA-ME.txt).*

---

## Key Features

### Performance, Frame Rate & Turbo
- **60 / 90 / 120 FPS smooth pacing** (`Auto`, `60`, `90`, `120 FPS`) across all three games, with smooth motion interpolation and adaptive frame pacing.
- **Turbo up to 6× anywhere** (battles, map walking, in-game menus, dialogues, and cutscenes; automatically paused on the title screen, F1/Home menu, and movies).
- **Separate Battle & Field Turbo speeds:** configure **Battle turbo speed** and **Other turbo speed** independently (`1×`, `1.5×`, `2×`, `3×`, `4×`, `5×`, `6×`), e.g., `6×` in battles and `3×` elsewhere.
- **On-the-fly Turbo controls:** adjust speed up or down without opening the menu using **`Turbo +`** (`=`) and **`Turbo -`** (`-`), both remappable for keyboard and gamepad, with live speed notices and a top-right `» Nx` badge.

### Display, Widescreen & Visual Enhancements
- **Modern Direct3D 11 presenter:** borderless fullscreen / windowed scaling (`F11` / `Alt+Enter`), FSR 1 upscaling, and clean aspect-ratio handling.
- **117 High-Resolution Paintings (`GAGART.DAT`):** 62 in III, 5 in IV, and 50 in V — upscaled and matched at runtime while keeping pixel-art characters, scenery, icons, and English text razor sharp.
- **Widescreen Painted Side Frames:** extends the original 4:3 game frames seamlessly out to 16:9, 21:9, and 32:9 (switchable between *Painted frame*, *Blurred picture*, or *Black*).
- **Scoped CRT Shader:** scanlines, phosphor mask, bloom, and curvature are applied **strictly to the inner pixel-art gameplay window** (`512×320` in III/IV, `576×352` in V, or `4:3` on full-screen pixel-art scenes), keeping painted frames, HD artwork, widescreen wings, and HD text crisp.
- **HDR & Color Grading:** optional HDR output (follows Windows HDR settings) with configurable paper-white brightness.
- **Optional HD Text:** high-resolution text rendering using a configurable font (`text_font` in `gagharv_runtime.ini`).

### Unified Title Screens, Load Modals & In-Game Settings Menu (`Home` / `F1`)
- **Consistent 5-item title screens** across all three games (*Continue*, *Load*, *New Game*, *Option*, *Exit*) with standardized centered logos and outpainted title backgrounds for III and IV.
- **No old title flash in III:** ED3's original 4-item title menu is fully suppressed during boot entry, Load, New Game, Exit, and Quit-to-Title transitions.
- **Unified translucent HD `Load` modal** in III, IV, and V (including replacing IV's original 1999 Win98 Load dialog, guarded against corrupt saves with x86 SEH).
- **Fast, cached `Home` / `F1` settings menu:** uses `Palatino Linotype` and custom NB3-styled ornate tab frames/arrows, full mouse and gamepad navigation, and opens directly from the title screen's **Option** item.
- **Native game options exposed in `Home` / `F1`:** `BGM device` (`Wave` / `Midi` / `MIDIStream` / `Silent`), `Sound effects` toggle (III/V), `Message speed` slider (IV), `Detail level` (III), and live volume sync.
- **HD ornate mouse cursors everywhere:** custom 128×128 diagonal pointer in each game's palette (gold/amber for III, gold/sapphire for IV, silver/cobalt for V) replaces **all** legacy low-res cursors across title, F1/Home, battle, map walking, in-game menus, and dialogues — moving in native screen pixels with zero OS cursor hijacking or autonomous jumping.

### Audio & MIDI SoundFont Synthesis
- **Built-in FluidSynth 2.6.4 synthesizer** (static C++11, zero GLib dependency, with `stb_vorbis` support for **`.sf2`**, **`.sf3`**, and **`.dls`** SoundFonts).
- Automatically creates a `Soundfont\` folder inside each game directory and lists installed SoundFonts in a dropdown on the **Sound** tab (active when `BGM device` is set to `Midi` / `MIDIStream`). Stays completely dormant with zero background threads or audio devices when no SoundFont is selected.
- **Unified Menu Sound Effects (`ui_sfx`):** clean, consistent *Move*, *Confirm*, *Cancel*, and *Error* sounds across all three title screens, Load modals, and the `Home` / `F1` menu — respecting `effects_volume`, focus mute, and III/V's SE toggle. Works **independently per game**: when only III or IV is installed, the mod plays its own built-in procedural chimes tuned to the same envelope and pitch profile; if V is also installed locally, it can optionally read the four menu WAV entries directly from the user's local `ED5_DT05.DAT` in memory (zero copyrighted audio bytes are shipped).

### Quality of Life & Compatibility
- **Full Gamepad Support** (Xbox, DualShock 4, DualSense): stick/D-pad movement, right-stick pointer, triggers as mouse buttons, `Back+Start` / `Share+Options` for settings menu, `RB`/`R1` for Turbo.
- **Quick Save / Quick Load** (`F5` / `F9`), **5 rotating automatic saves** on map transitions, **Dialogue history**, and **Screenshots** (`F12` full / `F8` clean without windows).
- **Save-safe & reversible installer:** backs up original files in `gagharv_patch\` so you can verify integrity (`Check`) or cleanly restore the original Japanese edition (`Remove`) at any time.

---

## How the Translation Was Made

The trilogy was localized into natural, literary English with a dedicated, multi-stage pipeline:

1. **Extraction & Format Preservation (`tools/falcom_text.py`, `tools/ed*/`):**
   - Scenario scripts, system strings, UI labels, and embedded graphics were extracted directly from Falcom's `LB DAT` archives while preserving all bytecode control codes, speaker tags, and pointer offsets.
   - Translation tables live as structured TSV files under `traducao/ed3/en/`, `traducao/ed4/en/`, and `traducao/ed5/en/`, verified with automated integrity checks (`tools/<game>/insert.py --check`).

2. **Series Bible & Cross-Trilogy Glossary (`traducao/serie/nomes.tsv`, `tools/biblia.py`):**
   - Before translating individual scenes, a unified terminology bible and character/place/item glossary was established across III, IV, and V so recurring motifs, names, spells, and lore stay consistent across the entire Gagharv trilogy.

3. **GameTrans Literary Localization, Poetic & Voice-Distinctiveness Review:**
   - Scripts were translated and then reviewed with **GameTrans** to eliminate stiff or telegraphic phrasing from the source text.
   - A dedicated literary and poetic pass revised **3,012 dialogue lines across 1,187 scenes** and **71 poetic/opening screens** across all three games, followed in **v1.1.0** by a full four-phase editorial audit locking **1,334 character `VoiceProfile`s** and **4,944 glossary terms**, polishing **875 additional lines** across comedy, wordplay, poetry, and character voice distinctiveness via blind A/B spoken table-read judging, and integrating deterministic syntactic dynamic-programming line wrapping (`tools/syntactic_wrap.py`) so articles, prepositions, and honorific titles are never left orphaned at line ends — with zero lint errors and zero clipped-text warnings.

4. **Crisp English Graphics & Fonts (`tools/desenha*.py`, `tools/imagens*.py`):**
   - Text-bearing graphics (titles, narration cards, chapter headings, map labels, credits, and UI elements) were re-lettered in English directly at final resolution. **English text is never passed through AI upscaling**, keeping every letter sharp against the high-resolution painted backgrounds.

5. **Opening Movie Subtitles via Temporal Clean-Plate Reconstruction (`tools/legenda_filme.py`, `tools/desenha_filme.py`):**
   - For ED4's opening movie (`ED4OP1.ovl`), the original video is kept untouched on disk while the patch ships only a compact overlay (`12.83 MB`, ~`6.9 MB` compressed — under the DLL's 16 MB cap).
   - Moving painted shots are reconstructed using **subpixel FFT phase-correlation tracking** (pan on cards 1–5, zoom on card 6), **temporal clean-plate compositing**, and **per-frame Poisson matching**, removing original Japanese lettering cleanly without visible smears or erased boxes behind the English text.

---

## Installation

1. Close all three games.
2. Run `LegendOfHeroes-Gagharv-English-Setup.exe` and select the game(s) you want to install or update.
3. Choose each **Game folder** (where the game is installed, or where it should be installed if installing from DVD/ISO).
4. Choose **ISO or DVD** to copy DVD data onto your drive (optional for already-installed games, though the game will continue asking for the disc without it). Each game needs up to **4.5 GB** of free space.
5. Click **Install / Update** and wait for verification.
6. Launch `Ed3_win.exe` (III), `ED4_XP.EXE` (IV), or `Ed5_xp.exe` (V).

*Note:* Avoid folder paths containing characters outside your Windows system codepage (e.g. Japanese characters), as the original executables cannot open from those paths. User saves are stored in `Application Data\FALCOM` (or `AppData\Roaming\FALCOM`) and are never modified or deleted by the installer.

### Silent / Scripted Installer Usage
```text
LegendOfHeroes-Gagharv-English-Setup.exe /install /quiet /game ed3 /disc "<ISO, drive, or folder>" "<game folder>"
```
Supported flags: `/install`, `/verify`, `/remove`, `/purge` (with `/remove`), `/lang en|pt`. Returns exit code `0` on success.

---

## Controls

| Action | Keyboard / Mouse | Gamepad |
| --- | --- | --- |
| Move / Navigate | Arrow keys, Mouse | Left stick / D-pad, Right stick (pointer) |
| Confirm / Talk | `Enter`, `Space`, Left click | `A` / Cross, `RT` / `R2` |
| Cancel / Game Menu | `Esc`, Right click | `B` / Circle, `LT` / `L2` |
| **Settings Menu** | **`Home`** or **`F1`** | `Back+Start` / `Share+Options` |
| Fullscreen / Window | `F11`, `Alt+Enter` | — |
| Quick Save / Load | `F5` / `F9` | — |
| Turbo (anywhere) | `Tab` (hold or toggle) | `RB` / `R1` |
| Turbo Speed + / - | `=` / `-` (remappable) | Remappable in **Controls** |
| Screenshot (full / clean) | `F12` / `F8` | — |

---

## Repository Layout

| Path | Description |
| --- | --- |
| `runtime/common/` | Shared Direct3D 11 presenter, `Home`/`F1` menu, input mapper, CRT/HDR shaders, FluidSynth wrapper, `ui_sfx`, and `title_modal.h` |
| `runtime/ed3/`, `ed4/`, `ed5/` | Per-game proxy DLLs (`ddraw.dll` for III/V, `winmm.dll` for IV), hooks, motion pacing, cursors, and title screens |
| `traducao/` | English TSV scripts, glossary (`serie/nomes.tsv`), and re-lettered image assets |
| `tools/` | Extraction, insertion, painting packing (`arte.py`), movie overlay builder (`legenda_filme.py`), and installer packager (`pacote.py`) |
| `installer/` | C# WinForms patcher/installer (`Setup.cs`), bilingual manuals (`README.txt`, `LEIA-ME.txt`), and `LICENSES.txt` |
| `third_party/` | Vendored FluidSynth 2.6.4 (LGPL-2.1) and `stb_vorbis` |
| `tests/` | Automated installer, UI layout, and runtime smoke tests |
| `docs/` | Technical notes, format documentation, and project logs (in Portuguese) |

---

## Building from Source

The runtime DLLs compile with MinGW-w64 / LLVM (`cmake-clang-v1` toolchain) on Windows:

```sh
sh runtime/build.sh ed3   # or ed4, ed5
```

After building, run the unit tests inside `runtime/<game>/build/` (`self_test.exe`, `midi_synth_test.exe`, and `ed5/motion_test.exe`).

To package the installer (requires extracted/patched local game workspaces — never committed to git):

```sh
python -X utf8 tools/pacote.py
```

---

## Licenses & Credits

- **Third-party libraries:** FluidSynth 2.6.4 (LGPL-2.1), AMD FidelityFX Super Resolution 1 (MIT), `stb_vorbis` (MIT / Public Domain), MinGW-w64, LLVM, and CRT shader credits. Full license texts are bundled in [`installer/LICENSES.txt`](installer/LICENSES.txt).
- **Trademarks:** *The Legend of Heroes*, *The Gagharv Trilogy*, and all original game assets are copyright © Nihon Falcom Corporation.
