"""Create the portable game folder without developer files or personal saves."""
from pathlib import Path
import shutil,json
ROOT=Path(__file__).resolve().parents[1];DEST=ROOT.parent/'Wrath Unleashed'
if DEST.exists():raise SystemExit(f'Refusing to overwrite existing folder: {DEST}')
DEST.mkdir()
shutil.copy2(ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe',DEST/'Wrath Unleashed.exe')
shutil.copytree(ROOT.parent/'OriginalGame/Wrath Unleashed Xbox',DEST/'GameData',ignore=shutil.ignore_patterns('*.log','*.tmp','*.dmp','Demos'))
(DEST/'assets').mkdir()
for name in ['online-board.bin','online-duel.bin']:shutil.copy2(ROOT/'assets'/name,DEST/'assets'/name)
(DEST/'MoviesPC').mkdir()
for movie in (ROOT/'MoviesPC').glob('*.mp4'):shutil.copy2(movie,DEST/'MoviesPC'/movie.name)
shutil.copy2(ROOT/'settings.ini',DEST/'settings.ini')
redist=Path('C:/Program Files/Microsoft Visual Studio/18/Community/VC/Redist/MSVC/14.51.36231/x64/Microsoft.VC145.CRT/vcruntime140.dll')
shutil.copy2(redist,DEST/redist.name)
for name in ['SaveData','Logs']:(DEST/name).mkdir()
(DEST/'READ ME.txt').write_text('''WRATH UNLEASHED - PC

Double-click Wrath Unleashed.exe to play.
Keep this whole folder together. No installation or development tools required.
Windows 10/11, 64-bit. GameData, MoviesPC and assets are required game content.

Your new profiles, armies and saved matches go in SaveData.
Video/audio preferences go in settings.ini. Logs go in Logs and can be deleted
when the game is closed. This folder contains no developer's personal saves.

SETTINGS
Use Settings at the top of the window. F10 opens Settings in fullscreen.
Alt+Enter switches fullscreen. Rendering resolution adjusts internal sharpness.

CONTROLS
Menus: point and click, or arrow keys and Space. Right-click/Escape goes back.
Move: WASD. Confirm/punch: left click or Space. Back/use: right click or Escape.
Kick: C. Jump: V. Camera: hold middle mouse and drag, or IJKL.
Triggers: mouse wheel or 1/3. White/black: Q/E. Start/pause: Enter or Tab.
Xbox-compatible pads and PS4 DualShock 4 are supported.
Steam Controller: add this executable to Steam and use a Gamepad input layout.

ONLINE
All players must use the same game version. Choose Host Online or Join Online.
On the same home network, clients use the host PC's local IPv4 address.
For internet play, the host forwards TCP 27880 and 27881 to their PC and shares
its public IPv4 address and matching session code. A session code alone does
not connect through a router. Networks behind CGNAT need a public IP or VPN.
Only the host pauses. Clients use Leave Online Game beside Settings, or F10.

SHARING
Send this entire Wrath Unleashed folder. The recipient runs Wrath Unleashed.exe.
If you have played this copy, remove your SaveData contents first if you do not
want to share your profiles, saved armies and matches. Keep the folder writable.
''',encoding='utf-8')
files=[p for p in DEST.rglob('*') if p.is_file()]
print(json.dumps({'folder':str(DEST),'files':len(files),'bytes':sum(p.stat().st_size for p in files)},indent=2))
