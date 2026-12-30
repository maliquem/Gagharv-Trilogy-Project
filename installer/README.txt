THE LEGEND OF HEROES III, IV AND V - ENGLISH VERSION FOR MODERN PCs
(Português: LEIA-ME.txt)

III: The White Witch     IV: A Tear of Vermilion     V: Cagesong of the Ocean

YOU NEED
One or more of the three games, in the Windows edition that Falcom sold on DVD in 2007: the installed game, the disc, or both.
The disc can be the DVD or an ISO image of it. This package brings no file of the games: only the translation, the new pictures,
the new program parts and the differences from the original files.

INSTALL
1. Close the games.
2. Run %SETUP% and mark the games you want.
3. In "Game folder", choose where each game is. If you only have the disc, choose where the game will be put.
4. In "ISO or DVD", choose the ISO file or the DVD drive. If the ISO files of the three games are together, one choice is enough.
5. Press "Install / Update" and wait. Each game needs up to 4.5 GB free, because the data of the DVD is copied to the disk.
6. Open the game: Ed3_win.exe (III), ED4_XP.EXE (IV) or Ed5_xp.exe (V), in the game folder.
Without the ISO or the DVD, a game that is already installed also becomes English, but goes on asking for the DVD.

WHAT THE INSTALLER DOES
- It checks every file first. If one is not the original of the version it knows, it stops and changes nothing.
- It keeps the original files in the folder gagharv_patch, inside the game folder. Do not delete that folder.
- If the computer turns off in the middle, open it again: "Install / Update" finishes, and "Remove" undoes.
- To update, run the new version and press "Install / Update". The disc is not asked for again.
- "Check" reads all the files again and says if one is different.

REMOVE
Press "Remove". The original files come back exactly as they were, and the data copied from the DVD leaves.
If the game itself was installed by this program, it stays, in Japanese. To delete it, delete its folder afterwards.
If there are automatic saves, quick saves or settings of the menu, the program asks if they should be deleted. The usual answer
is no. The saves of the game and the photos always stay.

KEYS
Arrows            walk, choose               Enter or Space   talk, confirm
Esc               cancel, menu of the game   Mouse            left button walks and confirms, right button cancels
Home              settings menu of this version
F1                the same menu (@secondMenuKey@)
F11, Alt+Enter    window or full screen
F5, F9            quick save, quick load (@quick_save@)
Tab               turbo anywhere (battles, map, dialogues, cutscenes; hold or toggle)
= / -             Turbo + / Turbo - (1x to 6x for current mode: Battle or Other)
F12               photo of the screen (@photo@)
F8                photo without the windows (@photo_clean@)
All of them can be changed in the menu, page "Controls", except the ones for the menu and for the full screen.

GAMEPAD (Xbox, DualShock 4 or DualSense)
Left stick or D-pad   walk                   A or Cross       talk, confirm
Right stick           pointer                B or Circle      cancel, menu of the game
RT or R2, LT or L2    mouse buttons          Back+Start, or Share+Options: settings menu
RB or R1              turbo, like Tab

SETTINGS MENU
Window, picture, colors, CRT, keys and gamepad. Everything is saved by itself. Selecting "Option" on the title screen also opens this menu. There are also pages for:
- General: also the picture profile. The game comes in Maximum; Original leaves the picture as it was.
  Paintings: the paintings, maps, title screens and the frame around the game in high resolution, or as they were. Characters and scenery stay in pixels.
  Sides of the 4:3 picture: what a wide monitor shows at the sides. Black; Blurred picture, the picture itself out of focus;
  Painted frame, as the game comes, the frame of the game carried on to the edge (black on the screens that have no frame).
- Colors: also HDR, when it is turned on in Windows for your monitor, and how bright the white of the game is in it.
- CRT: scanlines, phosphor mask, bloom and curvature applied strictly to the pixel-art game window, keeping painted frames, HD art and HD text sharp.
- Text: letters in high resolution instead of the ones of the game, and their size (@text@). They come turned off.
  Their font is the line text_font of gagharv_runtime.ini, in the game folder.
- Sound: BGM device (Wave / Midi / Silent), volume of the music and of the effects, whether the game goes silent behind other windows (@music@),
  and SoundFont selection for MIDI playback (place .sf2, .sf3, or .dls files in the "Soundfont" folder inside the game directory).
- Game: separate Battle and Other turbo speeds (1x, 1.5x, 2x, 3x, 4x, 5x, 6x, usable anywhere outside title/movies), Turbo key mode (hold or toggle), smooth motion, and target frame rate (Auto / 60 / 90 / 120 FPS, @highFps@). Use = / - (remappable in Controls as Turbo + / Turbo -) to adjust speed on the fly.
- Dialogue: what was said since the game was opened (@history@).
- Saves: the last five automatic saves (@save_folder@).

YOUR SAVES
- They are not in the game folder, but in your user folder: Application Data\FALCOM (on many PCs, the same as AppData\Roaming\FALCOM). The installer never touches them.
  If the name of that folder has letters that your Windows does not use, they are in the folder "user", inside the game folder.
- Saves of the Japanese version open in the English one. Some names inside them may stay in Japanese.
- Quick save has one place only: each one replaces the last. It works while you can walk, not in talks, battles or menus.
- Automatic save happens when you go to another map, in five files that take turns (@save_folder@).
- Photos are in your Pictures folder, in a folder with the name of the game.

COMMON PROBLEMS
- "Windows does not let this program change this folder": in "Program Files" only an administrator changes files. The best is to
  have the game in another folder, such as C:\Games, because the game also keeps its settings beside it. Or right-click the
  installer and choose "Run as administrator".
- "The file is not the original one": another patch changed it. Put the original file back, or install the game again.
- The game asks for the DVD: run the installer again and choose the ISO file or the DVD.
- The game closes as soon as it opens: look at the names of the folders where it is. None of the three opens if they have letters that
  your Windows does not use, such as Japanese ones. Move the game folder to a simple place, such as C:\Games. Everything goes with it, and
  nothing has to be installed again.
- Something is wrong with the picture or the keys: close the game and delete gagharv_runtime.ini from the game folder.
- The game closed by itself: gagharv_runtime.log, in the game folder, says what happened.
  If Windows does not let the game write there, the file is in %LOCALAPPDATA%, in the folder with the name of the game.
- A Tear of Vermilion (IV): in our tests the game closed by itself twice, on 2026-12-22, and the cause was not proven. It has not
  happened again since. To be safe, save now and then; the automatic save helps too.
- Uninstalling with the original program of Falcom: press "Remove" here first.

WITHOUT A WINDOW (for scripts)
%SETUP% /install /quiet /game ed3 /disc "ISO file, drive or folder" "game folder"
Also: /verify, /remove; /purge (with /remove, also deletes automatic saves, quick saves and settings); /lang en or pt.
It ends with 0 if all went well and 1 if not, and says why.

The licenses of the code of other authors are in LICENSES.txt.
