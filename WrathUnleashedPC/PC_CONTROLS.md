# Wrath Unleashed — PC controls and settings

Launch **Run Wrath Unleashed.cmd** in the project folder.
The same desktop window now stays open while maps and modes load.

Open **Settings** in the game window's menu bar. **F10** opens the settings
popup in fullscreen. **Alt+Enter** switches fullscreen/windowed.

## Controls

Keep the game window focused. Select menu options with the arrow keys,
then left-click or press Space to confirm.
You can also point at a menu entry to highlight it and left-click to select it.
This includes text menus and Bonus Gallery tiles. Right-click goes back.
Intro movies play in the same game window; Enter, Space or Escape skips a movie.

| Action / original button | PC input |
| --- | --- |
| Move / select board tiles | WASD |
| Menus / directional pad | Arrow keys |
| A: confirm / punch | Left mouse button, Space, or Z |
| B: back / use | Right mouse button, Escape, or X |
| X: kick | C |
| Y: jump | V |
| Camera | Hold middle mouse button and drag, or IJKL |
| Left / right trigger | Mouse wheel up/down, or 1 / 3 |
| White / black buttons | Q / E |
| Start / pause | Enter or Tab |
| Back button | Backspace |

Actions vary with game mode and the controller configuration selected in the
original game. Connected controllers continue working alongside these controls.
The **Settings -> Controls** entry shows the mapping while playing.

## Controllers and matching button prompts

PS4 DualShock 4 controllers now have a native Windows input path for USB and
Bluetooth. Connect the controller in Windows, then launch the game normally.
Cross corresponds to Xbox A, Circle to B, Square to X, Triangle to Y, Options
to Start, and Share to Back. Sticks, directional pad, L1/R1 and L2/R2 are mapped
alongside keyboard and mouse input. Native Sony rumble, gyro and touchpad
features are not implemented. Report decoding and input integration were tested;
a physical PS4 controller was not connected for a hands-on test.

For the Steam Controller, add the game executable as a non-Steam game in Steam:
`WrathUnleashedPC/build/RelWithDebInfo/WrathUnleashedPC.exe`. Launch it through
Steam with a Gamepad layout enabled in Steam Input. See [Valve's Steam Controller setup guide](https://help.steampowered.com/en/faqs/view/33E8-5EDF-24E6-4CFB). This uses Steam
Input's gamepad compatibility path rather than a native Steam Input actions API.

**Settings -> Button prompts** offers Automatic, Mouse and keyboard, Xbox,
PlayStation, and Steam Controller. Automatic follows the last meaningful input:
keyboard uses SPACE/ESC, mouse uses LMB/RMB, native Sony input uses PlayStation
labels, and XInput uses Xbox labels. PlayStation shapes use `X`, `O`, `[]`, and `/\` in the original bitmap font. The initial screen also changes to PRESS
ENTER, PRESS OPTIONS, or PRESS MENU as appropriate. Prompt selection is saved.

Steam Input and other remappers can present a controller as an Xbox pad. Choose
PlayStation or Steam Controller manually in that case. Prompts describe the
standard mapping; arbitrary custom Steam Input remappings are not queried.

## Sharper rendering

**Settings -> Rendering resolution** selects real GPU rendering at:

- 640 x 480 (original)
- 960 x 720
- 1440 x 1080 (default)
- 1920 x 1440

Close the game and launch it again after changing rendering resolution.
These options increase the internal color/depth render targets, not just the
window size. Original texture assets remain unchanged. The picture retains its
4:3 shape, with black side bars on a widescreen display.

**Window size** changes the display window immediately. Fullscreen fits the
rendered picture to the monitor. Settings are saved in `settings.ini` beside
this file and survive normal gameplay restarts.

## Audio

The audio output now preserves the game's mixed samples and sends them to
XAudio2 at the correct sample count. **Settings -> Volume** changes volume
immediately and saves it. Choose a nonzero volume if Mute is selected.
Pinned audio buffers now have device addresses distinct from graphics memory,
so loading more textures cannot redirect audio reads into unrelated bytes.
Playback now follows each voice's sample rate and pitch, with interpolation
across audio buffers. A stereo limiter prevents overlapping effects and music
from hard-clipping. The Xbox DSP effects remain approximated by stereo mixdown.

## Current performance

The latest first-map strategy board measured **65-71 FPS at 1920 x 1440** on
this RX 7800 XT / i7-10700F system. At 1440 x 1080 it measured 64-71 FPS.
Combat measured **52-90 FPS at 1920 x 1440** after loading in the tested desert
arena. Heavier fighting scenes still fall below 60 FPS. Loading and initial
shader compilation can cause larger temporary drops. These are sampled real
game frame counts with profiling and diagnostic capture disabled.

The renderer now sends finished frames directly to the GPU window. The same
window, controls, fullscreen and resolution settings remain available. CPU
presentation remains the fallback; `RECOMP_GPU_PRESENT=0` selects it for
troubleshooting. Native GPU texture uploads, render-target sampling and compact
vertex streams improve speed without reducing geometry or texture detail.

Large combat terrain meshes previously stopped at 4096 indices, leaving major
holes. They now stream through the bounded renderer while keeping triangles,
strips, fans and quads connected. Both fighters, health/energy bars, attacks and
returning from a fight to the board were tested. Other arenas, fighters and
special effects still need broader verification. A full match has not been
verified, and a universal 60 FPS minimum is not established.
## Profiles and Centaur stability update

New Profile -> Hard Disk -> empty slot -> enter name -> Done now creates and
saves a profile. Profile selection survives restarting the application. A test
profile named PROFILE1 is available in the first slot. Saves are in SaveData/UDATA.
Centaur combat routines and attack-state checks were recovered; two Centaur vs
Unicorn encounters completed and returned to the board without the earlier
failure, including a run with scripted movement and attacks.

A faster exact texture lookup retains texture-change validation and full detail.
The latest heavier board scene measured 57-58 FPS at 1920x1440 (1355 draws),
while brief Centaur combat samples measured 95-105 FPS. These differ from the
older test scenes above and do not establish a universal 60 FPS minimum.
# Quit to Desktop

The main screen now has a **Quit to Desktop [F12]** button beneath Options.
Click it with the mouse or press F12 while that screen is visible. It closes
the persistent frame and its game workers. The F12 shortcut is inactive on
the board and in combat. The extra command currently uses mouse/F12 rather
than the original controller menu's up/down selection.



Confirmed Versus creature choices stay locked while hovering. Click **Change P1 / Change P2** or press **F1 / F2** before choosing a different creature.

## Army Builder Back navigation

Army Builder now handles Back at page level through the native menu dispatcher, so right-click works over the player row, army layout, Load, Save, Undo, and empty background. Escape uses the same path. An isolated runtime regression verifies return to Wargames without skipping a menu; see tools/test_army_back.py. Both the Documents personal copy and F: shared testing copy were updated with the verified executable.


### Empty/deleted army slots (2026-11-10)
The native Army Load confirmation now checks the selected profile/slot and its empty flag before changing the builder or undo army. Deletion only marks the saved record empty, retaining its payload; mouse selection could previously reach the load action and copy that stale payload. The guard covers both builder load modes and does not affect saving into empty slots.

An isolated native menu regression marked a populated diagnostic slot empty while keeping its existing data, clicked it, and verified the complete current and undo army records stayed unchanged. Re-enabling the slot loaded its expected layout normally. This reproduces the deletion flag transition in memory; it does not delete personal save files. Test and rollback executables are in diagnostics/empty-army-slot-final. Both personal and shared copies were updated and hash-verified; saves/settings were retained.


## Edit Save Data (2026-11-11)

Profiles > Edit Save Data supports Rename, Copy and Delete for profiles, armies, battle saves and campaign saves, including unloaded profiles. Profile copies preserve progress and all saved games; renaming preserves the active player. Four profile slots and eight slots per item category are enforced. Names accept 1-9 letters, digits, spaces or hyphens, without leading/trailing spaces. Escape or right-click cancels a dialog; from the list it closes the editor. Cancel never writes changes.

Existing saves are backed up under SaveData/SaveEditorBackups before an edit or deletion. These backups stay outside the native save enumeration. Verification evidence and test limits: diagnostics/save-editor-verified/REPORT.md.


## Teamfighter empty teams (2026-11-11)

Each team needs at least one fighter before confirming. An empty team shows ADD UNIT; confirming it returns to its roster picker instead of advancing into the crashing fighter-selection screen. Both empty teams and one-empty/one-ready were tested through native menu input, followed by valid team selection. Evidence: diagnostics/teamfighter-verified/REPORT.md.


## Build 1.2.5: confirmed Battle maps

Clicking a map locks the native selection and shows its name. Mouse hover and wheel input cannot alter the map during or after confirmation. Press Back (Escape/right mouse button) to reopen the list before choosing another map. Runtime validation confirmed Collision stayed selected across the old list area and wheel input; Back reopened the list and Temple Quest could then be selected. Evidence: diagnostics/map-lock-125-final/result.json.
