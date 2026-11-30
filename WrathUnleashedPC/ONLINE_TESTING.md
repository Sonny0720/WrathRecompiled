# Online testing

All peers must run identical executables. The sharing and Desktop copies must be updated together after verified online changes. Preserve SaveData and settings.ini when replacing an executable.

## Rebuild and protocol checks

Build outputs were removed after publishing at the user's request. Recreate them before running tests:

```powershell
cmake -S . -B build
cmake --build build --config RelWithDebInfo --target WrathUnleashedPC wrath_netlab_endpoint --parallel 4
python tools/test_netgroup.py
```

The endpoint suite covers 2â€“4 players, board authority, transitions, helper lifecycle, primary fighter identity, disconnects and state validation. WRATH_PROTOCOL_CASE selects one named case.

## Native game checks

Online teams use the retail w_team1..4 settings. The host chooses Team 1..4 for each active player/bot before Create Host; matching team numbers are allies. Joiners receive the same read-only assignments. At least two opposing teams are required. Room settings lock on creation, and destroying the room unlocks team choices again. Saved matches retain their teams and lock those choices during resume.

Online save version 4 appends four team IDs. The reader validates older v1/v2/v3 checksums at their original file sizes, fills their original free-for-all teams, and normalizes in memory; existing files are left alone until saved or completed. Team values and opposing sides are validated before launch. The native runner's --teams 1,1,2,2 option checks same-team rejection, shared lobby choices where the complete roster waits before Start, and the native team settings on every peer after loading.

Verified 2026-10-21: three humans with P1/P3 allied matched lobby assignments and 600 native board frames with no divergence. Four-player 2-vs-2 with two allied humans and two allied bots passed native team checks, checkpoint creation, completed-slot deletion, unrelated-slot preservation and independent menus after victory. Resuming that checkpoint retained its teams, produced one restored turn announcement per peer, preserved the unfinished save and matched 931 board frames. Save-format and completion cleanup tests passed, including legacy v1/v2/v3 conversion and invalid team rejection. Both game copies were published before clearing generated builds and diagnostics.

The main screen's JOIN DISCORD link sits opposite BUILD 1.0.0 and opens https://discord.gg/Kny6PNzaQS in the default browser. Native checks on 2026-10-21 verified the exact link through mouse clicks at standard and wide window sizes, its visible placement, and no activation from Wargames. The diagnostic WRATH_TEST_DISCORD_LINK path captures the requested URL instead of opening a browser; normal launches use ShellExecute. Both packaged executables were updated before cleanup.

tools/test_online_menus.py starts isolated game copies and cloned diagnostic saves. Its --help lists lobby, bot, movement, combat and result-return checks. Its jobs and stop files apply only to those diagnostic instances. Never close a player's game to run a probe. Reusable pages are in tests/fixtures. Tests require the newly built executable and PDB in build/RelWithDebInfo.

Useful regression settings:

- WRATH_TEST_BOARD_ABSENT_TILE=1 clears and restores host tile references at board frames 650/651; run without --collision.
- WRATH_TEST_BOARD_TURN_DRIFT=1 changes the client's current turn at board frames 1/650 and requires host correction. The authority record adopts the host turn before membership, AI, move and end-turn decisions without repeating BeginTurn/healing.
- WRATH_TEST_EPOTHOS_CENTAUR=1 with --collision --finish-fight exercises that combat and its board return.
- WRATH_TEST_TEMPLE_VICTORY=1 plus WRATH_TEST_MATCH_WINNER=1 explicitly declares Player 2 the match winner at frame 600. Both peers must acknowledge completion, detach shared inputs and return to private menus. The runner opens Army Builder only on the host and requires the client to remain in Wargames. No board equality is expected after detaching.
- WRATH_TEST_TURN_ANIMATION_SKEW=host-late checks native turn transitions when local animations finish at different times.

A match win ends shared input before local victory/results/menu control. Full and partially filled lobby disconnects clear the host roster and disable Start. Loading barriers allow up to five minutes; socket failures record the operation and byte progress. Normal state validation remains enabled during online gameplay.

Diagnostic logs and generated copies under diagnostics/ are disposable. Historical source/artwork backups remain in sibling Project Archives/maintenance-history-2026-10-20.zip. Historical evidence archives and the cleanup manifest were retained; automatic approval review rejected deleting those saved records as part of temporary-output cleanup. Real saves and online checkpoints remain in their original folders. The game recreates its normal logs when run. Local scripted tests do not establish complete remote-internet or gameplay coverage.


Latest verification: Player 2 victory, acknowledged session close, native results OK on both PCs, and host-only Army Builder navigation passed without network failure. Both packaged copies were updated before removing generated builds and diagnostics.


## Completed saves and restored announcements

A confirmed match winner clears host save slots resumed or written by that session. Each slot is tracked by its normalized save checksum; a replacement save is retained if its contents no longer match. Associated slot backups/temporary files are cleared, and Slot 1's matching latest.wuon alias is removed so it cannot repopulate the slot. Disconnecting or quitting an unfinished match does not run completion cleanup. Existing player saves are not removed by maintenance or tests.

Turn-caption Play is one-shot for each constructed native event. During online restore, temporary captions wait until the archive is ready; superseded captions are completed silently, and the surviving caption uses the restored current player's ID. Further captions for that restored turn stay silent until the current turn advances, including captions created after restoration finishes. BeginTurn/healing is not repeated to announce the turn.

Build and run wrath_online_save_finish and wrath_online_save_format for filesystem coverage of all three slots, their backups, the legacy alias, replaced saves, and format compatibility. Native completion tests can use WRATH_TEST_ONLINE_SAVE=1, WRATH_TEST_ONLINE_SAVE_SLOT=2, WRATH_TEST_SAVE_PLAYER=1 and WRATH_TEST_MATCH_WIN_FRAME=900 to save a Player 2 checkpoint and then confirm a winner. The runner keeps a diagnostic checkpoint copy for a second restore test, verifies completion deletion and preservation of other slots, and checks a single restored announcement. WRATH_TEST_EXPECT_RESTORE_PLAYER=1 requires Player 2's announcement. All such files belong under diagnostics and are removed after testing.

Verified 2026-10-21: filesystem tests passed for slots 1/2/3 and replacement protection. Native two-player tests passed for saving slot 2 then winning, loading that Player 2 checkpoint with exactly one correct announcement per peer and 863 matching board frames while retaining the unfinished save, and resuming into slot 3 then winning and deleting it. Unrelated saves were preserved, and host-only menu navigation remained private after completion. Generated build and diagnostic outputs were removed after publishing both game copies.


## Bot faction choices

Before Create Host, the host can choose Aenna/Water, Epothos/Fire, Durlock/Earth or Helamis/Air separately for each possible bot seat (P2/P3/P4). A choice is used only when that seat is filled by a bot; a human joining that seat keeps their own faction. Inactive seats are disabled. Choices freeze with the other room settings, and resumed matches display their saved factions without allowing changes. Existing room/save faction fields carry these assignments, including duplicate-faction color reservations.

The menu runner now applies --factions to bot seats as well as human seats, deliberately gives a human seat a different bot preference, and checks the agreed launch factions on every peer. When a checkpoint is produced, it also checks the saved faction metadata.

Verified 2026-10-21: four-player room with two humans and two Aenna bots, human faction override protection, allied teams and duplicate-faction colors passed with 1,693 matching board frames. The native checkpoint retained all faction assignments; resuming it passed with 773 matching board frames, one restored announcement per peer, and the unfinished save retained. Both runs had no crashes or network failures. Host control layout was visually checked.


## Bot colors

Host bot-seat controls include Automatic and the four named color variants for the chosen faction. Changing a faction refreshes its color names. Choices lock on Create Host and saved matches display their saved colors. Humans retain color priority, followed by explicit bot choices and then automatic bots; a duplicate requested color uses the next free variant for that faction. Chosen bot colors travel through existing room and save fields.

The menu runner accepts --bot-colors with one zero-based color variant per player (-1 means Automatic), verifies requested bot variants on both launches and checks checkpoint color metadata. Human-seat preferences remain ignored when a human connects.

Verified 2026-10-21: two-human/two-bot match with Aenna bots explicitly White and Blue passed with 1,535 matching board frames, correct launch colors on both peers and exact saved color metadata. Resume retained those colors with 594 matching frames and one restored turn announcement. An Automatic bot alongside an explicit Blue bot received Gold, preserving Blue for the explicit selection, with 286 matching frames. All runs passed without crashes or network failures. The complete host panel was visually inspected at 720-pixel client height.

## Bot profiles and simplified joining

Host bot settings sit beside the room controls. Each possible bot seat has independent faction, color, profile and saved-army choices. Profile choices use profiles loaded on the host; the army list contains Default army plus valid saved armies matching that bot's faction. Profile/faction changes reset that seat's army. Only missing human seats use these preferences. Profile display names and packed army counts travel through existing room/save fields, so clients do not need the host's local profiles. Resuming displays saved names and saved custom/default armies read-only.

Join Online hides host-only map, player-count, team and Start controls, while retaining address/port/code, local faction/color/profile/army, connection controls and the shared roster. The host panel is wider to fit independent bot controls without increasing height.

--bot-army-fixture seeds two different armies into two profiles inside owned disposable test processes. The runner selects each bot's profile and army, checks profile changes clear stale choices, verifies saved army counts and checks hidden host controls on the join panel. Real profiles are never changed by these probes.

Verified 2026-10-21: four-player room with two humans and two bots using separate STEVEN/PROFILE1 profiles and distinct saved armies (packed counts 6984265/6984266) passed. Changing profiles cleared stale army selection. Exact bot names/armies/colors/teams persisted in the checkpoint. New match: 1,410 matching board frames. Resume: 668 matching frames, saved armies retained, one restored turn announcement per peer, unfinished save retained. Neither run crashed or reported a network failure. Join controls visibility checks passed and both redesigned panels were visually inspected. Generated builds/test files/logs are cleaned after publishing both game copies.


## Client board presentation, combat pause and host rules (2026-10-22)

The host sends the native board animation enum alongside movement/action/pose state. Clients change animation through the native SetAnim path, which selects the model clip rather than merely copying an enum. Selector activation and perimeter visibility are synchronized; clients rebuild or clear the native legal-tile hull when selection/mode changes. Extra client HUD stack entries are closed through the game's native PopHudItem path, including their normal close callbacks.

A synchronized combat pause no longer treats per-frame fighter tick callbacks as the complete actor registry. Paused packets are consumed and verified against host state without adopting absent actor updates or learning primary identities. Unpaused combat retains strict primary identity validation. The pause input gate updates immediately on the synchronized pause request.

Host Online offers All Easy, All Normal, All Hard or Per bot, with independent difficulty for each possible bot seat. It also exposes the original six Modify Rules controls: turn limit, turn timer, arena timer, mana, arena combat and overlord killed. Original native mana multipliers at Xbox VA 0x582064 are 0.5, 1 and 2. Choices freeze on room creation and are restored read-only with saved matches. Join Online keeps these host-only controls hidden. Both players must use this updated executable because the lobby and board snapshot payloads changed.

Online checkpoints use version 5 and retain individual levels and rules. Versions 1 through 4 remain readable: their shared AI difficulty supplies each bot level, and rules use the previous online defaults. Old files are validated before in-memory migration and are not rewritten on read. Save format and completed-slot cleanup tests pass, including explicit v4 migration.

Verified: protocol agreement with 2/3/4 players; asymmetric paused fighter callbacks; active-combat primary identity rejection; temporary helper-registration skew recovery. Native four-seat/two-human match applied all six non-default rule choices and independent Easy/Hard bots on both peers, saved the exact options and completed 1,439 matching board frames. An injected extra native client HUD window closed correctly. Resume retained all options with 566 matching board frames, one restored announcement per peer and the unfinished save preserved. A separate native visual probe deliberately invalidates the client animation enum and pose, then checks recovery through native animation/model paths.

Local diagnostics exercise selected paths; they do not certify every creature, spell, map or remote Internet session.

Final native regressions: board movement for both players passed with 1,512 matching board frames and 1,510 matching pose samples, including recovery of an invalid client animation enum. Epothos (LCgod) versus Fire Giant passed a synchronized native pause at frame 49 and unpause at frame 149: 300 matching input/timing/character-state samples and no arena audit mismatch with isolated simulation RNG. The keyboard/controller menu smoke test did not deliver an accepted native combat pause, so the targeted regression uses the diagnostic native pause request instead. All probes use copied executables and isolated saves.


## Version 1.0.1 menu cleanup

Host Online lists only the nine regular strategy boards. The internal duel ID remains available to direct diagnostics and existing data, so retail map IDs do not shift. The main-screen label and Windows file/product metadata are 1.0.1. Verified the native host dropdown contains War Field, Temple Quest, Seventh, Collision, Spellbound, Neutral Zone, Siphon, Portal Shift and The Race, with no Combat Test entry. Both packaged executables are updated before generated builds, test copies and logs are removed.


## Version 1.0.2: authoritative board world state (2026-10-23)

Current source: F:\Decomp Recomp Projects\Wrath Unleashed Project\WrathUnleashedPC. Installed game: C:\Users\steve\Documents\Wrath Unleashed. Sharing copy remains the Wrath Unleashed folder beside the source. The project shortcut was retargeted from Downloads to its moved launcher, working directory and icon on F:.

Reviewed all six supplied OBS recordings (2026-10-22 23-35-25, 23-39-11, 23-51-57, 23-56-10; 2026-10-23 00-01-49, 00-15-56). The user identified Discord-bordered footage as the client and fullscreen footage as the host. Visible examples include lingering Resurrect/spell menus, missing gate/creature presentation, different current mana, and different final score/mana/win/loss totals.

Previous board verification covered creature tiles/health and turn ID. It did not cover native player mana/statistics, structure state or gate browsing. A new pointer-free, bounded, delta-compressed world record supplies native player current/total mana, score, wins/losses, previous-turn counters and displayed names; structure identity/owner/ghost/collapse/active state; serialized hex metadata; and spell-label fade state. The checksum now incorporates adopted player/structure/hex values. This is separate from creature motion records, which now include native alive/dead/status, owner/realm/team and gate browsing/focus state.

Corrections use native functions where resources or dependent state are involved: TString assignment for names, Resurrect for a missing live creature, SetAnim for model clips, SetGhosted for structure effects, ChangeTile for terrain rendering, and gate-network/browse functions for link ribbons and focused destinations. Stale spell FX deactivate without repeating EndCast turn/mana effects. Excess client HUD windows close through PopHudItem even when no local selector callback ran. Native resource pointers, render objects and local controller pointers are never sent between peers. Both peers must use 1.0.2.

Verification on isolated copies: full/delta protocol agreement with 2, 3 and 4 players; deliberate state mismatch and primary identity rejection; paused fighter handling. Native Siphon recovery deliberately corrupted client mana, scores, names, result counters, structure ghosting, spell captions, menu depth and creature animation/alive state. All recovered, with 1,988 matching board frames and 1,985 matching pose samples during two-player movement. A four-seat/two-human match with separate bot levels and custom rules recovered the same injected world drift, saved exact options and completed 1,299 matching board frames. Gate open/close initiated only on the host rebuilt the client browser and closed it again, with 2,751 matching board frames and 2,744 matching poses; final host/client screenshots were visually compared. Combat returned to the board through three synchronized scene sessions with 133 matching post-return board frames. Save-format compatibility and completed-slot cleanup tests pass.

The restored four-player victory regression also compares native GetFinalScore, cumulative mana, wins and losses for every player after Game_PreEndGame, rather than assuming a matching winner implies matching statistics. The initial 60-second run reached matching victory values but ended during the longer four-player cinematic; it was repeated with a longer allowance for results/menu checks. Local test coverage does not certify every spell/creature combination or remote Internet conditions.

Final extended restore/victory run passed: exact per-player native result values matched, the restored turn announced once, the completed slot 2 was deleted while unrelated saves remained intact, and host-only Army Builder navigation stayed private. Native two-player combat returned to the board without errors. Version 1.0.2 was then copied to the relocated sharing and Documents game folders; generated diagnostic/build files are cleaned after publication while real saves/settings and archives are retained.


## October 25 online and desktop fixes

- Crash log: TCCStratMapCam::SetFocus wrote through an invalid player index during board restoration (guest return addresses 0x295E3A / 0x295FC1). Its retail constructor omitted index initialization. Initialize to the native -1 sentinel and validate the four-player index after camera archive serialization.
- Reconciled combat poses now use the native world-matrix setter so render/model transforms refresh with authoritative fighter state.
- Windows GUI subsystem with mainCRTStartup preserves worker/relaunch argument handling without allocating a console.
- Persistent host listener, immediate named join/departure notices, empty-seat roster updates and replacement joins. Room config includes explicit connected membership. Vacant seats release color reservations.
- The original optional web-directory implementation was subsequently replaced by Steam matchmaking; see the Steam integration verification below and PUBLIC_LOBBIES.md.
- Scenery shadow reconstruction covers large translucent/multiplicative world textures and depth-writing scenery passes, retaining opaque material filtering.

Verification:

- Two-player guest departure/rejoin, board -> combat -> board: three verified sessions, no crashes/network failures, 216 matching post-return board frames.
- Four human seats on Siphon: P2 departure/rejoin preserved P3 and P4; all four peers started and matched across 507 board frames.
- Epothos/Fire Giant: 900 matching input/timing/health/physics frames including immediate combat pause/resume; 234 matching hazard samples.
- Protocol agreement for 2, 3 and 4 isolated endpoints passed.
- Hardware regression passed, including interpolated 512x512 scenery masks with depth writes, generated shadows, static masks and preserved opaque point sampling.
- Directory lifecycle/ownership/expiry/validation unit checks passed. Real native menu + local HTTP integration verified publication, browser selection, join, player count, private withdrawal and retained host after departure. Actual internet reachability requires a deployed shared service and reachable gameplay ports.
- PE subsystem verified as Windows GUI (2). Saved games and settings checksum checks preserved all 19 protected files.


## Steam integration â€” October 25

The downloaded official Steamworks SDK 1.65 supplies discovery and reliable P2P. The web directory implementation and its standalone server tests have been removed. Public queries filter by this game, the executable/launch assets/helper/runtime fingerprint, waiting state and worldwide distance. Private lobbies use Steam friends-only visibility and can be joined by steam: lobby code by friends of the host.

WrathSteam.exe owns Steam callbacks and persistent connections. Its lifetime follows the persistent game-window process, rather than a board/combat worker. SteamNetworkingSockets transports ordered reliable chunks between local TCP adapters so the existing verified game protocol and title-reload flow are retained. Only authenticated lobby members with the matching session/build header can reach the host's fixed local room/game ports. Host teardown closes discovery before leaving; match start locks joins. Initial Steam handshakes allow relay/auth startup time. Both executables use the Windows GUI subsystem; the helper statically links its C++ runtime.

Verified against the real Steam client/service:

- Steam initialization and logged-in user access.
- Temporary public lobby creation and discovery using the actual matchmaking backend.
- Friends-only visibility update and disappearance from public search.
- Same-account self-join rejected without destroying the host room.
- Native Host menu creation, live visibility switch, room destruction and retained menu.
- 2,097,152 exact bytes through both TCP adapters and actual encrypted Steam network-loopback socket pairs; fragmented bidirectional stream reconstruction passed.
- Existing direct-IP guest departure/rejoin and board -> combat -> board remained intact: three verified sessions, 211 matching post-return frames, no crashes/network failures.
- All 19 protected save/settings files unchanged.

Limit: only one Steam account/PC was available here. A complete match across two separate accounts/PCs and an actual internet relay path have not been verified. The integration is a Spacewar App ID 480 development/test build, not a proper Steam release under a game-specific App ID.

Published main executable SHA256: EE1C7DC77227862DA994913DA113DBC7FD46DF5BD3ACF8239E40355FB89D1B0D.
Published Steam helper SHA256: 5CD622C7A2A3F7E930DEEC5998DC5B216286DA2AF2764188A4F99A96DBA3172A.


## Build 1.0.3 lobby discovery checks (2026-10-25)

The signed-in Steam account created a public test room. Searches included it for the matching map and two-player capacity, excluded it for another map or three-player capacity, and included it again with unrestricted filters. The native Steam Matches menu repeated these checks and displayed the host account, profile, map and occupied/total slots. Private visibility, host-menu lifetime and same-account join rejection also passed. The Steam stream smoke test verified 2,097,152 bytes through both TCP adapters and actual encrypted Steam loopback sockets. These are one-PC/one-account checks; a full match over separate PCs/accounts remains unverified.

Hardware rendering regression passed. Desert and plains combat captures were inspected; the reported square scenery shadows were not clearly reproduced, so no speculative shadow-rendering change was included in this build. A 300-frame plains two-copy check with isolated simulation RNG matched input, timing, character state and sampled hazards. A separate desert capture without isolated RNG matched character state but differed in hazard audit values; it was not counted as a passing synchronization check.


## Combat-transition correction (build 1.0.3)

A client adopting the host's early board-to-combat loading intent could bypass the retail SaveBoard call. Its next return could then deserialize an older state.stt against the current roster. The supplied log shows an early adopted board transition, then a camera/archive alignment error, repeated end-of-file reads, heap exhaustion and an access violation after combat. Combat relaunch now ensures this worker has completed the native board archive write. The ordinary writer records completion so the safeguard does not repeat it. Save formats and existing online slots are unchanged.

An isolated four-slot match with two human endpoints and two bots deliberately skipped the ordinary board archive write on both endpoints. The transition safeguard wrote the current archive on both, combat completed, and both returned to the board: three verified sessions, 164 post-return board frames, zero board mismatches, no crash or network failure. Host-first board and combat loading protocol tests passed with two and four endpoints. Tests used local direct transport; a separate-account Steam combat match remains unverified.

Steam's helper now requests its own 1 ms Windows timer period and polls at 1 ms. An encrypted Steam network-loopback/TCP-adapter test verified 2 MiB plus 64 sequential small exchanges. The small exchanges took 860 ms before the polling change and 594 ms and 578 ms afterward. This measures local adapter scheduling, not an Internet FPS improvement. Public/private discovery and map/capacity filters also passed afterward.

The ordinary two-player native transition path also passed: board to combat and back, three verified sessions and 201 post-return board frames with zero mismatches and no crash or network failure. Both tested game folders received the corrected 1.0.3 executable and updated Steam helper; protected save/settings hashes remained unchanged.


## Build 1.0.4 (2026-10-26)

Pause-menu Quit reached the worker exit, but the persistent frame waited for its entire session job to become empty. The Steam helper intentionally survived map workers and therefore kept that job nonempty. Ending an online session now terminates the remaining session processes and replaces the job before starting the title worker. Native Quit leaves the Steam lobby before requesting that restart. The old executable reproduced the permanent black screen in an owned Steam host/AI test. The corrected executable returned to the title through native Quit from both board and combat pause menus, keeping the same desktop frame.

Movement overlays now include the host's native tile distance/membership flags, outline/fade fields and border vertex count in the existing delta-compressed world snapshot. Clients rebuild their own border resources from the host tile mask; no peer pointers or GPU resources are copied. Cached overlay state is reapplied before the local hull draw so an optional client cursor tick cannot hide the authoritative overlay again.

The two-copy movement regression generated an eight-tile native host range, corrupted client tile masks/fade, and verified adoption plus a rebuilt 360-vertex border at the actual draw. The final run compared 1,384 board frames and 1,382 unit-pose frames with zero mismatches, crashes or network failures. A four-slot/two-human/two-bot match completed board/combat/board with three verified sessions and 174 matching post-return board frames. Transport agreement tests passed with two, three and four endpoints. Steam quit was tested on this PC with the signed-in account and AI fill; client overlay/gameplay comparisons used direct local transport. A full Steam match across separate PCs/accounts remains a user test.

Both installed game copies were updated to 1.0.4. The existing Steam helper/runtime were retained unchanged. Generated builds, diagnostic clones and test logs were removed after verification; user saves/settings and the supplied last-run.log were preserved.

## Build 1.0.5 (2026-10-26)

The supplied host and client logs both report a clean socket EOF at frame 3324 after the authoritative defeat at frame 3242. The host then takes over the disconnected player. These logs establish a transport closure, but do not identify the Steam helper's original closing path.

The Steam adapter previously closed streams when an application receive queue exceeded 4 MiB. It now grants byte credits with a 256 KiB receive window, so a stalled game applies backpressure instead of overflowing that queue. Authenticated streams awaiting a replacement game worker have the same five-minute loading grace as the native protocol. Removed the age-based discard of queued stream tails. Steam closure reasons and adapter failures are written into the game log through inherited helper output handles. The adapter wire header is WUSTEAM2; both PCs must update their game and helper together.

Validation: 8 MiB passed byte-for-byte through actual encrypted Steam network-loopback sockets and both local TCP adapters after a four-second receiver stall. The test exhausted sender credits, bounded the observed adapter receive queue at 262144 bytes, recovered, then passed 64 request/reply rounds. A separate ordinary 2 MiB/64-round test passed. Native agreement tests passed with two, three and four endpoints. Steam public discovery, host account name, map/player filters, private toggle and same-account rejection passed. A full internet session on two separate Steam accounts remains unverified.

The final native four-slot/two-human/two-AI test routed both lobby and gameplay TCP lanes through actual encrypted Steam socket pairs. AI player 3 fought AI player 4; both copies completed board/combat/board with three verified sessions, 155 post-return board frames and zero mismatches or network failures. The first attempt timed out at menu startup before networking; the retry passed. This is an on-PC Steam loopback test, not a two-account internet test. Both game installations received matching 1.0.5 executables, rebuilt Steam helpers and runtime files. All 24 protected save/settings/log hashes were unchanged. Generated build/test folders were removed after validation.

## Build 1.0.6 (2026-10-28)

Client end-turn requests now queue even when they originate in a menu callback outside the shared simulation scope. Tagged requests travel upstream and the host accepts only the active guest's request; authoritative execution remains shared. Two- and three-endpoint tests accepted two active-client passes and rejected an inactive player's pass. The native three-player board test issued pass commands only from the active peer, visited all three turns, and compared 1051 board frames and 1048 pose frames with zero mismatches.

Camera/fade model-hidden flags are no longer treated as authoritative unit existence. Missing tiles and undeployed actors remain authoritative; visible actors retain local camera culling. Both clients passed a deliberate host-only model cull test. Movement range geometry rebuilds when any synchronized range attribute changes, rather than only one membership byte; both clients repaired deliberately corrupted masks/fade at the actual hull draw.

Steam streams now exchange directional EOF records and keep the return direction open for final replies. A gracefully closed Steam handle is invalidated so cleanup cannot immediately cancel its linger. WUSTEAM3 requires matching updated helpers on every PC. The 8 MiB stalled-reader test passed, exhausted credits, bounded adapter queues at 262144 bytes, recovered and verified 64 exchanges plus a final reply after half-close. A four-slot/two-human/two-AI native Steam-loopback match completed board/combat/board and 132 post-return frames with no mismatches or disconnects.

A final transition regression exposed a size collision: the two-player input envelope and an authoritative selector envelope can both be 108 bytes. Input receive now verifies the WUG2 message type as well as size, allowing terminal board phases to drain to the host's loading intent. The residual-selector transition passed with two and four endpoints.

Live input is drained concurrently rather than blocking successively on each player's exact buffered sample. Host lead is bounded by completed verification snapshots, reset at every scene, and skipped for phases without snapshots. Short presses/clicks survive drain-only polling. Guests consume queued host frames after transient stalls without an extra local pacing sleep. Three endpoints maintained approximately 60 simulation FPS through an 80 ms RTT relay, including repeated 250 ms stalls on one guest. Steady-network client input latency was about 110 ms on both 1.0.5 and 1.0.6 under that relay; these changes improve stall recovery rather than removing authoritative round-trip latency. The slow-host test retained matching timestep digests and real-time game speed, with 99.17% board delta compression.

Steam hosting now allocates a separate loopback backend instead of occupying the direct-IP room port. The real Steam UI test created/destroyed a Steam room, then hosted directly on port 27880 in the same process, without restarting. Discovery, host names, filters, private visibility and same-account rejection passed.

The retail repeated low-resolution interface blur is bypassed through combat pause/resume and menu/movie transitions; the original effect remains available through an explicit diagnostic environment override. Embedded movie teardown redraws the parent. Common GPU shaders compile/cache on a CPU worker during intro playback, with serialized cache writes and no worker access to the D3D device/context. An isolated cold-shader startup reached the menu and logged common shader preparation during the real movies. Movie mouse-skip passed. Scenery mask reconstruction now covers reverse multiplicative blend ordering and passes without depth testing; the hardware regression passed these cases as well as opaque filtering, alpha test, depth, blending, specialized programs and projected shadows. This is not an exhaustive visual comparison of every combat map.

The final native three-player combat test synchronized pause/unpause and completed board/combat/board with 142 matching post-return frames. Full two-PC/three-PC internet play with separate Steam accounts remains an external test.

Final protocol suite: all 39 cases passed after message-type discrimination was added. The exact published Steam helper passed 2 MiB integrity, 64 request/reply rounds and the half-close final-reply check. The SDK emitted shutdown IPC assertions after the owned smoke-test parent exited; the transport command itself succeeded with exit code 0. Both game folders received verified matching 1.0.6 game/helper/runtime files. All 58 protected save/settings hashes remained unchanged. Generated builds, diagnostic copies, logs and Python caches were removed; existing installed game logs, archives and SDK files were preserved.


## Shadow follow-up (2026-10-29, build 1.0.6)

The repeated dark openings circled in the grassland screenshot belong to the retracting crystal traps. Draw isolation and the scenery atlas confirmed they are separate from generated shadows. Their artwork is preserved as requested. The mip-chain, larger-target, depth-offset and transparency experiments were discarded.

Generated 64x64 render-target masks projected onto the world now use cubic B-spline reconstruction factored into four bilinear samples. It applies only to alpha/multiplicative blended, depth-tested projections without depth writes. Opaque render-target use, static scenery/trap textures, UI and intermediate blur passes retain their existing sampling. No shadow-target enlargement or additional readbacks were added.

Validation: the complete hardware regression passed. New impulse-mask checks exercise simple and general shaders and distinguish cubic reconstruction from ordinary bilinear sampling; opaque use and an identical static scenery texture retain their original result. Isolated 720p unicorn arena smoke tests passed in E_Plains_1 and E_Desert_2, with inspected close-up and wide captures and no CPU fallback transitions. These are short visual smoke tests, not exhaustive combat or internet-session certification.

Both game folders received the matching tested executable; the version remains 1.0.6 and Steam helpers are unchanged. The 58 current save/settings hashes were unchanged by publishing. Four installed save/profile files had changed earlier during the investigation; their current contents were preserved rather than restored. Generated builds, captures, test copies and logs were removed after validation; existing installed game logs, SDK and archives were retained.


## Build 1.0.7 (2026-10-29)

Cached generated shadows could become a fixed block/grid pattern after GPU-to-CPU synchronization or off-screen target eviction. Readback contains linear pixel rows, but an invalid or evicted render target could subsequently be uploaded through the swizzled-texture decoder. Live aliases now rebuild the GPU image directly from the linear rows. Evicted small targets retain bounded, content-signed layout metadata; changed/reused texture RAM must match its signature before receiving linear interpretation. The GPU target cache remains at 32 entries and no additional per-frame readbacks are introduced. Original trap/scenery artwork and Steam protocol/helper behavior are unchanged. The menu build label and executable resource version are 1.0.7.

Regression evidence: a nonuniform 64x64 mask failed after CPU synchronization with exit 83 before the fix; a 40-target churn test then failed with exit 93. Both pass after the fix. The full hardware regression also verifies that a new swizzled texture reusing an evicted target's address is not misclassified, and that static scenery/opaque sampling retain their expected results. Fixed an existing test-buffer lifetime error so readback storage remains alive through the complete regression. The depth-format experiment was not included in the release.

Isolated 1080p smoke checks passed for Aenna versus unicorn on E_Plains_1 (35 seconds) and unicorn mirrors on E_Desert_2 (25 seconds), with no recorded errors. An additional Aenna comparison deliberately forced a CPU synchronization in both the previous and corrected alias paths. These are local short combat/rendering checks, not exhaustive fights or a new internet-session certification.

Both game folders received matching 1.0.7 executables. All 31 protected current save/settings files remained unchanged. Generated build/test folders, captures, logs and Python caches were cleaned after validation; installed game logs, SDK, original assets and project archives were retained.


## Client Pass Turn confirmation and icon follow-up (2026-10-29, build 1.0.7)

The native Pass Turn confirmation pauses the game through the shared pause path. Filtering all guest input during that pause left the client able to open the confirmation but unable to select or confirm an answer. Board confirmations now accept only the active connected human player's inputs and pointer; combat pause and pauses during an AI turn remain host-controlled. Guest Start remains filtered and the existing host-validated end-turn request is unchanged.

The real two-player menu regression reproduced the inert client Pass Turn popup before the fix. The corrected test opens it from the client's White button, selects Yes with Left/A, and verifies the shared turn advances. The final run passed with 1227 matching board frames and zero mismatches. A separate host pause/resume test passed with 1128 matching board frames; guest Start/A did not alter the host's pause. The three-endpoint pause filter test cycles ownership through the host and both clients and passes. Menu-specific regressions hold the relevant turn steady instead of requiring unrelated automatic movement from every player. These are local host/client checks, not a separate two-account internet test.

The supplied transparent dragon medallion replaces the application icon at every size from 16 through 256 pixels, including the window/taskbar sizes. All ten embedded icon resources were verified byte-for-byte against the rebuilt ICO. The source PNG is retained unchanged. Both game folders received matching updated executables, remaining at version 1.0.7; both online players need the updated executable. Protected saves/settings, installed game logs, original assets and archives were preserved; generated tests/builds/logs were cleaned after validation.

## Client board borders, visibility and animation follow-up (2026-10-29, build 1.0.7)

Movement border repair now checks the tile membership used to build the native mesh, together with its hull and buffer, rather than trusting equal vertex counts and current masks. This repairs stale geometry even after masks have already been restored. Client pose corrections preserve native sleeping state instead of repeatedly waking models. Board snapshots also reconcile pointer-free native clip, phase, loop, playback speed, blend, fade and opacity state; matching action IDs no longer conceal a diverged one-shot player. Missing local models are recreated through the native animation entry. Camera culling remains local; authoritative missing/dead unit state remains shared.

The initial two-player recovery test passed 1196 board frames and 1193 pose frames with zero mismatches, including deliberately wrong border geometry with matching masks/count and hidden active models with incorrect playback/fade. Protocol agreement passed with two, three and four endpoints using the expanded snapshot. The full earlier protocol regression suite also passed. These are local host/client tests; a separate remote Steam session remains unverified.

The combined three-player regression passed: all three human slots moved; 2841 board frames and 2837 pose frames matched with zero mismatches or network failures. Both clients recovered deliberately stale pose, movement masks and same-count border meshes, hidden active models, playback/fade corruption, local camera culling and authoritative absent tiles. The visual-drift probe checks preservation of native sleeping state rather than assuming every valid unit must remain awake.

The final executable also passed native board/combat/board transition testing, including 217 post-return board frames with zero mismatches, crashes or network failures. Both game folders received matching executables. All 2052 protected save/settings/cache hashes were unchanged. Generated build/test output was removed after validation; installed logs, saves, original assets, SDK and archives were retained.

## Join dropdowns and Close Menu (2026-10-29, build 1.0.7)

The compact join layout now preserves the total dropdown height for faction, local profile and saved army. Previously MoveWindow reduced each combo to 26 pixels, clipping the list while wheel selection still worked. The join Back button is now Close Menu and remains visible in Steam Matches at the bottom of its list, returning to its direct-view position when switching tabs. Host Back is unchanged.

A rebuilt isolated game passed actual control mouse clicks for all three dropdowns, list-height checks, repeated Direct Join/Steam Matches switches with Close Menu visible, and closing from Steam Matches. Both installed game executables were updated and SHA256 verified. All 2052 protected save/settings/cache hashes remained unchanged. Generated build/test output and Python caches were cleaned; installed logs, saves and archives were preserved.

## Remember host setup and simplify labels (2026-10-29, build 1.0.7)

The host button now reads Close Menu, with enough width for the full label; the Steam checkbox reads Use Steam. Host preferences are stored in SaveData/online-host.ini (under WRATH_SAVE_DIR when overridden). Map, player count, local faction/color/profile/army, teams, per-bot faction/color/profile/army/difficulty, shared difficulty, fill bots, Steam visibility and Steam transport are remembered. Session codes and active online match state remain separate. Preferences are saved on close and before creating a room or adopting a saved match. Active rooms and resumed-match settings do not overwrite the normal host preferences. Dependent selectors restore in order through their native handlers; missing profile/army names retain a safe available default.

An isolated native menu test changed every saved selector and checkbox, closed/reopened the host menu, then fully restarted the game and compared all selections successfully. Both host labels passed exact text checks. Both game folders received SHA256-matching executables. All 2052 protected save/settings/cache hashes remained unchanged. Generated build/test files and Python caches were removed; installed logs, saves, assets, SDK and archives were preserved.

## Host preference exclusions (2026-10-29, build 1.0.7)

Host preferences no longer read or write board map (107), player count (108), P1-P4 teams (122-125), or public lobby visibility (176). Legacy entries in existing online-host.ini files are ignored. New host menus therefore use their constructor defaults: War Field, two players, separate teams 1-4, and public visibility off. Other remembered options, including all six rules, remain in the preference allowlist. Saved-match restoration is unchanged.

Verified the exact exclusions and retained rule/checkbox entries, and completed the full build successfully. Both installed executables were SHA256-verified after copying. All 2053 protected save/settings/cache files remained unchanged. Generated build and diagnostic output was cleaned; installed logs, saves, assets, SDK and archives were retained.

## Native Port Settings and direct address reset (2026-10-29, build 1.0.7)

Unchecking Use Steam in the host menu replaces a stale steam: lobby code with the PC's current local adapter addresses, matching the original direct-host address display. No external public-IP lookup is performed.

Options now draws a centered, clickable Native Port Settings entry above Controls using the original game font. Its hit target only activates while the original Options list is visible. A native settings panel offers rendering resolution, fullscreen/windowed mode, window size, button prompts, Controls (the existing keyboard guide) and Close Menu. Existing handlers apply display mode, window size and prompts, and save them in settings.ini. Rendering resolution saves for next launch. Tab navigation and Escape are supported. The original Options entries, audio settings and F10 access remain intact. A WRATH_SETTINGS_FILE override allows isolated test preferences without altering real settings.

The real game test clicked Options then the new entry, changed resolution/window size/prompts, switched fullscreen and windowed, and fully restarted a separate game instance to verify restored selections. The pre-existing audio volume stayed unchanged. Toggling Steam off replaced a deliberately stale Steam address. Both the initial and final enlarged label builds passed, and the final Options layout was inspected visually. Both installed game copies received SHA256-matching executables. All 2054 protected save/settings/cache files were unchanged; generated builds, tests and captures were cleaned while installed logs, saves, assets, SDK and archives were retained.

## Widescreen, volume and fitting menus (2026-10-29, build 1.0.7)

Native Port Settings now includes saved Widescreen Off (4:3) / On (16:9) and the existing five volume levels. Widescreen applies next launch: the saved console video preference controls the widescreen flag, hardware and CPU presentation fit the selected aspect, and pointer coordinates map through the same viewport. Native window sizing follows the chosen aspect. Rendering stays in the title's native anamorphic framebuffer layout. Rendering resolution, window size and button prompts were removed from F10 while their handlers remain available to the new panel. F10 retains fullscreen, volume and Controls.

Settings, Host and Join menus now fit within the game client area and respond to changes in window size/fullscreen. Controls retain their original readable sizes and combo list heights. Overflow uses native scrollbars; narrow Host windows stack the bot/rules column below the main setup. Native settings is bounded by the owner client and monitor work area. Layout is fitted immediately and refreshed while open. Steam Matches keeps the shared Close Menu button positioned correctly through scrolling/tab switches.

The isolated actual-game regression passed at 4:3 and 16:9, checked the removed F10 command IDs, changed/persisted widescreen and volume across a full relaunch, resized Native/Host/Join menus to 560x400 and back to 1000x780, checked menu bounds, reached the host's final rule and the native settings Close button by scrolling, and switched to Steam Matches. Both installed executables were SHA256-verified. All 2054 protected save/settings/cache files stayed unchanged; generated build/tests were cleaned and installed logs, saves, assets, SDK and archives retained.


### Online board pause visibility (2026-10-30)

The host's native Start callback and the shared freeze flag could arrive before a client's local pause-window activation. Opening the child menu alone was insufficient: a missing entry in the native board window stack left it outside update/render traversal. Board pause now broadcasts one host-owned open-and-pause operation. Each peer attaches the existing pause window through the native parent stack if necessary, avoiding duplicate entries. Its transition updates once from the shared UI clock while the world remains paused; native traversal draws the original menu. Resume completes the normal native close transition. Offline pause and active-client Pass Turn confirmation ownership are preserved.

The fault was reproduced with a diagnostic that skips the client's local Start callback. The three-peer native menu regression now requires a fresh menu render on every peer for each of three pause/resume cycles and verifies that guest Start/A cannot alter the host pause. It passed with 1,891 matching board frames and 1,888 matching creature poses, with zero mismatches or disconnects. Three-peer host-only pause/input filtering and shared pause-open authority protocol checks pass. The paused combat actor-census regression passes. Saves and settings were checked against 2,066 pre-test file hashes and remained unchanged. These are isolated local processes; separate-account Steam internet verification remains external.

The final client Pass Turn regression also passed: 1,846 matching board frames and 1,841 matching poses, zero mismatches, with the client selecting Yes and advancing the shared turn.


### Current-player board pause permission (2026-10-30)

Online board Start/Pause now belongs exclusively to the current connected human player, including a client. The host's own Start is filtered during a client's turn, other clients' Start is filtered during all off-turn frames, and no human receives board pause permission during an AI turn. Paused menu buttons and pointers remain restricted to the active player. Combat pause ownership remains host-controlled. The host replica still publishes the shared native pause-window operation so all peers display the same menu.

The input protocol regression passes host, both client owners, and an AI-turn interval. A real three-player test pauses and resumes from player 2, verifies that the host and player 3 cannot open or operate that pause, confirms a fresh menu render on all three peers, and then uses client Pass Turn. It completed 1,878 matching board frames and 1,873 matching poses with zero mismatches, crashes, or disconnects. These are isolated local tests, not a separate-account Steam internet test.


### Build 1.0.8: combatant-only pause (2026-10-30)

Combat pause permission is derived from the two authoritative primary fighters' input streams and intersected with connected human seats. Spectators, including a spectating host, cannot pause or operate the pause menu. Board pause remains restricted to the current human turn. Either combatant can open or close pause; both participants' menu controls are routed to the native controller that opened it. Shared Start edges invoke the original combat menu from its per-frame update, once per frame, independently of profile-specific Pause bindings. Start is consumed so holding it cannot also accept Resume. New pauses are blocked during victory teardown. After unpausing, absent per-frame actor callbacks are allowed a bounded 120-frame recovery interval; strict primary validation resumes as soon as both fighter callbacks return.

The four-endpoint regression verifies both fighting clients can pause when the host and fourth player are spectators, and that either fighter's menu controls are accepted. The three-endpoint board input permission regression and paused actor-census regression pass. A real three-player match transitions from board to combat, blocks spectator Start/A/B, opens the menu from the client on every peer, resumes from the host, then opens from the host and resumes from the client. It continues for 25 seconds after those cycles with no crash or network failure. This is local verification, not a separate-account Steam internet test. The main-menu label and Windows executable metadata both read 1.0.8. Existing saves and settings were preserved.

### Combat health bars and confirmed impacts (2026-11-03)

Online arena HUD logic now runs once after fighter reconciliation, using the current authoritative health rather than the client's collision prediction. The normal native HUD state machine still drives the original bar, trailing damage indicator and transitions. Maximum health accompanies the existing fighter pose record, using its previously reserved word. Client damage/death prediction remains suppressed.

The native GLOBAL_STRIKE_IMPACT and GLOBAL_BLOCK_IMPACT start/stop events also accompany the existing combat pose exchange. They contain a whitelisted resource ID, owner index, effect instance ID and world matrix. Each client resolves its own resources and invokes only the presentation message; it does not apply damage again. Matching locally predicted impact starts are suppressed. There is no extra network round trip. All players need the updated executable.

`python tools/test_combat_hud.py` runs two isolated games with deliberately wrong client health at HUD update time, host-only damage/healing, changed maximum health, and host-only strike/block effect starts, restarts and stops. It compares actual native bar targets, trailing values and state selection for both fighters, plus the confirmed effect event stream and local effect matrices. `--legacy` restores the old HUD ordering as a negative control: authoritative fighter health still matches, but the display diverges. The fixture never runs in a normal game and uses disposable saves. Separate-account Steam internet verification remains external.

Verification: 900 shared combat frames and 1,800 native HUD samples matched exactly, including the host-only damage/heal transitions and maximum health. Every tested strike/block start, restart and stop was received with the matching effect identity and world matrix. The legacy HUD-order control produced 412 differing HUD samples despite matching fighter health. The three-player native lobby/board/combat test passed both combatants' pause/resume cycles with no crash or network failure; three-endpoint full/sparse/chunked pose transport also passed. These checks do not certify separate-PC Steam internet behavior.


### 2026-11-03: AI board camera and preview on spectators

The board selector snapshot now resolves the current scene's selector from the
board manager, including on peers where its optional native cursor tick did not
run. AI turns also include the native strategy camera's scalar view and
interpolation values in the existing selector packet. Clients adopt them before
rendering the AI's cursor journey; human-turn camera control and local camera
resources stay local. This adds 168 bytes to the existing phase, no round trip.

Validation: a host/client/AI native match passed 2,261 board frames with zero
board mismatches. A host/two-client/AI match passed 1,841 frames with zero board
mismatches and all four turns exercised. The AI-specific regression compared 17
moving-camera samples and 17 nonempty tile-preview samples across all three
peers. Both clients recovered deliberately offset follow targets. Native
AI planning/movement was used rather than scripted AI move confirmations.
Repeat with `python tools/test_ai_presentation.py`. These are local connection
tests; internet Steam testing still requires separate PCs. All peers must use
the updated executable because the selector phase now includes camera values.


### 2026-11-03: Native menu scrolling and credits wheel

The shared native settings/lobby layout batches child-window movement, skips
unchanged positions during its resize timer, and invalidates the whole exposed
canvas after a scroll. This prevents copied control pixels/trails and repeated
per-control repainting. Parent painting clips child controls.

Credits wheel input adjusts the retail credits clock: down advances three
lines per notch, up rewinds, with fractional wheel deltas supported and bounds
at the start/end. The retail renderer, fades and completion callback remain in
use. The hook is reapplied by apply_pc_prompt_hooks.py.

Validation used an isolated game/save copy at a small 644x461 client size.
The host's 81 controls moved together through 867 pixels; the join menu's 38
controls moved together through 124 pixels. Both returned to their original
positions after scrolling to the top; the host capture showed clean repainting.
The live native credits accepted down/up input, clamped to time zero and the
final roll position, and completed normally back to the main menu without a
crash. tools/probe_menu_scroll.py repeats the owned-lobby placement check.


### Build 1.1.0: pause visibility follows the opener (2026-11-03)

Clients now render Options and Quit during host-opened pauses. They hide those
entries only during a client-opened pause. The opener's menu identity stays
latched throughout the pause; existing sender authorization still determines
who can operate host-only commands. Both board and combat menus use this rule.
The main-menu build label and executable file/product versions are 1.1.0.

Validation: native two-player host pause/resume passed 1,865 matching board
frames. Active-client pause/resume passed 1,389 matching frames, verified hidden
Options/Quit on the client, and rejected off-turn pause/menu input. The final
host/two-client run entered the native Options screen through a host mouse click,
verified callback 001E9360 active and visible on all three peers, captured matching
host/client Options screens, returned to pause and resumed across three cycles.
It completed 2,275 board frames with zero mismatches or network failures. The
four-endpoint combat pause filter also passed, including a check that client
pause origin remains restricted while participant navigation changes.

An initial three-player pause attempt missed a client render within the test's
15-second deadline; the final three-player run rendered on all peers. A controller
navigation fixture selected Resume instead of Options; the final Options check
uses the visible entry's actual mouse position. Tests used isolated local copies
and direct connections; separate-account Steam internet verification is external.


### Build 1.1.0: Genie startup pose and disconnect identity (2026-11-03)

The reported log contained a client `invalid pose component` before its socket
closed, followed by host AI takeover and `primary fighter identity/count mismatch`.
The Giantess/Genie LC pair reproduced the first failure at frame 1: Genie's
76-body/43-part model had allocator bytes 0x71657320 in component 7 of untouched
current/previous pose records. That is +1C, the unused fourth lane of the native
translation vector. The wire record now canonicalizes this padding to zero and
the receiver leaves local padding alone. All real animation/physics values still
receive the existing finite/range checks; nonzero wire padding is rejected.

Fighter identity now remembers each actor's original human stream for a
confirmed disconnected-seat conversion to native AI (-1). The native input
stream/controller still changes normally. Only that authorized conversion is
canonicalized; different types, other stream changes and missing primary actors
remain subject to strict validation. The same stable identity is used in scalar
and full-pose snapshots, including adoption checks. Invalid-pose diagnostics now
include actor/type/stream, record word and raw bits.

Validation: the exact LC Giantess/LC Genie pair failed before the padding fix,
then passed 900 live combat-input frames with zero input, timing, character-state
or full articulated/visible-pose mismatches. A separate three-seat match with two
human processes and AI fill entered combat, deliberately removed the client,
and continued with native AI takeover without the primary identity failure.
Both tests used disposable local saves/processes. Repeat with test_netlab.py
--group --frames 900 --pair 'IGiantess(LC_Giantess),IGenie(LC_Genie)' --two-human
--live-source --stable-rng --combat-stress --authoritative --pose-only, and
 test_online_menus.py --players 3 --humans 2 --bot-difficulty 2 --collision
--drop-in-combat --drop-guest 1 --seconds 80. Separate-PC Steam testing is external.


### Build 1.1.1: bound client presentation backlog (2026-11-03)

The supplied side-by-side recording showed client board/camera updates trailing
host updates. The live host could previously lead completed client verification
by half the 64-frame storage ring. A slower client could therefore display more
than a second of queued authoritative frames. Live lead now uses the negotiated
RTT/input flight allowance (3..24 frames), rather than storage capacity. Waiting
still drains new input and control records; strict verification, local input
sampling and client catch-up behavior remain enabled. The title build label and
executable file/product versions are 1.1.1.

A repeatable uneven-speed benchmark adds 33 ms client work per frame, with a
fast host and zero simulated network RTT. Before: 21.24 simulation FPS and
1,424.717 ms client-view guest-input age. After: 21.33 FPS and 94.133 ms age;
client-view host-input age changed from 1,392.742 to 62.750 ms. These are synthetic
endpoint input-age measurements, not hardware button-to-photon measurements.
Repeat benchmark_net_latency.py with --players 2 --input-latency --fast-host
--slow-client-ms 33 --rtt 0 --seconds 8 and a fresh --label.

Three endpoints with steady 80 ms simulated RTT maintained 60.16 simulation FPS
and measured 109.414 ms client-view guest-input age. With repeated 250 ms guest
stalls, the tighter bound held it to 139.593 ms, at 51.91 FPS during that stress
run: waiting for a stalled renderer trades some host throughput for bounded
presentation delay. All benchmark runs had no network/state failure.

Native host/client movement plus a three-second client-window minimize/restore
passed 1,044 matching board frames with zero mismatches. Native LC Giantess/LC
Genie combat passed 300 matching full-pose/state/input/timing frames. Host-first
combat loading checks passed with two and four endpoints. These are local and
simulated-network tests, not separate-PC Steam internet certification.


### 1.1.1: shared unsaved-options confirmation

Host mouse slider adjustments modify only the host's local options. Native
profile/visual/brightness dirty checks could therefore open a confirmation on
one peer and pop the settings screen on another. The network frame now publishes
three host dirty flags; the native pause-settings comparisons consume that
snapshot on every peer. Preferences, pointers and settings values remain local.
Network reads stay on the network frame rather than asynchronous UI callbacks.
Offline options retain their original comparisons. Generator hooks preserve the
three native comparison wrappers when regenerating source.

Validation: native two-instance board replay changed host brightness with the
mouse while the client's brightness stayed different. Both rendered the same
“Exit without saving options?” prompt, No returned both to Video, Yes returned
both to Options, and both resumed the board (pause stage 0) without network
failure. Screenshots were inspected for both peers at each step. The fixture
also inverted client comparison diagnostics; the shared outcome still matched.
The endpoint checks exercised all eight dirty-flag combinations with two, three
and four players, plus the three-player pause-UI sequence; all passed. Early
manual fixtures cancelled slider editing before testing exit, and one replay
paused before client startup had settled; these were replaced by the complete
native confirmation/cancel/discard/resume regression in test_pause_settings.py.
These are local checks, not a separate-PC Steam internet test. Both installed
executables were updated without changing version 1.1.1 or user saves/settings.
Task-owned temporary diagnostics were removed after verification.


### 1.1.1: client first selection after turn handoff

Board camera scalar/interpolation authority previously applied only to AI
turns. It now applies to human turns too, using the existing 41 value fields;
no native pointers or camera resources are transferred. Selector word 21 now
carries the native hover/range refresh clock (+0x35C), so a new turn cannot
retain a different refresh delay on a replica. Clients invalidate their cached
movement border once at each turn handoff before rebuilding from authoritative
tile membership; no BeginTurn callbacks, healing or announcements are repeated.

Validation: the three-instance native board replay pressed Select as the turn
changed to client 1, then selected Move without cancelling/reselecting. All
three peers showed an active matching range before frame 650. Camera drift and
an incorrect selector clock were deliberately injected on both clients and
corrected; the existing missing-range/stale-GPU-border regressions also passed
on both clients. The final run passed 819 matching board frames, zero mismatches
or network failures, and inspected host/client screenshots matched. Endpoint
agreement checks passed at 2/3/4 seats with the new timer and camera words.
An earlier two-player held-turn probe verified camera/range and 1,331 matching
frames but failed its unrelated requirement that both players make a scheduled
move; the dedicated first-selection regression supersedes that fixture. Startup
file/role handling in the new test harness was corrected before the final run.
These local tests do not certify a separate-PC Steam session. Installed copies
remain version 1.1.1; user saves/settings are preserved. Temporary diagnostics
were removed after verification.


### 1.1.1: Steam combat throughput cap

The Steam helper configured SendRateMin=128 KiB/s and SendRateMax=10 MiB/s.
The bundled Steamworks 1.65 steamnetworkingtypes.h states that this SDK needs
both values equal for a manually configured rate. The actual connection status
confirmed 131,072 B/s, rather than the larger maximum. A typical articulated
combat frame in this test carried 13,296 pose bytes alone, explaining the severe
simulation stall once combat began. Both clamps now use 2 MiB/s. The 256-KiB
stream credit, bounded receive queue, reliable delivery and half-close handling
are unchanged. Only the Steam helper transport allowance changes.

Measured with the actual encrypted Steam network-loopback socket adapter:
2 MiB transferred in 16,625 ms before (SDK rate 131,072 B/s), 1,047 ms after
(SDK rate 2,097,152 B/s). LC Giantess/LC Genie native combat measured 11.00 FPS
before, 51.23 FPS after; direct-IP loopback measured 50.22 FPS on this workstation.
The fixed Steam and direct-IP runs each passed 600 full-pose, physics/health,
input and timing frames with zero mismatches. The direct run separately
reported one arena-audit difference at frame 600; the pose-only fixture reports
that audit independently of the matching actor-state checks. The initial 300-frame baseline
had matching poses/state but failed the fixture's input-diversity threshold
(only two distinct input hashes); its throughput measurement remains valid.
A fixed-helper 8-MiB test with a four-second stalled receiver passed, kept its
queue <=262,144 bytes and verified the final reply after half-close. One early
concurrent helper test emitted SDK shutdown IPC warnings after its successful
transfer; the final transport checks ran sequentially and passed.

The native combat fixture can now use --steam-proxy, report measured simulation
FPS, and optionally select an owned baseline helper via WRATH_TEST_STEAM_HELPER.
No public lobby or messages to other players were created by these loopback
checks. They do not certify a separate-PC internet/relay connection. Both game
folders receive the updated WrathSteam.exe; version remains 1.1.1. Task-owned
benchmark executables, logs and save copies were cleaned after verification.


### 1.1.2: shared board-to-combat entry

Unit occupancy/motion snapshots do not initialize the native battle-entry
callbacks, opponent references or camera sequence. Host commits through
0x00277FD0 are now queued as bounded roster-index pairs and broadcast at the
common board boundary after move commits. Each peer resolves its own actors
and invokes the original native entry exactly once. Client-local triggers
cannot independently restart entry; duplicate host pairs within one pending
batch are collapsed. Offline calls retain native behavior.
No host pointers, animation resources or script objects cross the connection.
The source-generation hook preserves the wrapper. The menu label and Windows
file/product versions are 1.1.2.

Validation: a three-human direct-IP lobby with deliberately early client arrival
passed, starting pair 0,1 on frame 300 with identical native entry flags, action
6 and reciprocal opponent links on all three peers. All reached the combat
reload barrier on frame 463 and loaded combat with no crash/network failure.
The dedicated asymmetric-trigger test withheld the guest's collision callback:
only the host committed pair 1,0 on frame 307, but both peers initialized the
same native entry state and reached the reload barrier on frame 528. Captured
views were inspected on both peers. That direct-worker fixture ends at the
handoff; the persistent-window lobby test verifies the replacement combat
worker. The fixture initially chose a self-pair (rejected by validation), then
was corrected to distinct opposing actors. Endpoint agreement tests exercised
empty and multi-pair batches with two, three and four players; all passed.
These are local direct-IP checks, not separate-PC internet certification.

Both installed game executables were updated to 1.1.2, retaining the fixed Steam
helper. All players require the matching executable because the board protocol
has a new battle-entry phase. User saves/settings and archives were preserved;
task-owned temporary logs, screenshots and test save copies were removed.

### F10 mouse cursor
Opening a native menu now keeps the arrow cursor visible, clears held mouse buttons and releases renderer mouse capture. Closing it restores the normal cursor policy. The persistent frame forwards menu entry/exit to the renderer so presentation cannot hide the pointer during the popup. Version remains 1.1.2. Incremental RelWithDebInfo build passed; an isolated board instance opened the F10 native popup successfully. Full physical-pointer interaction was not automated.


### Shared match-ending cinematic (1.1.2 follow-up)
The session previously detached immediately after Game_PreEndGame, leaving the winning faction sequence, animation RNG, camera and subsequent timing local. It now stays shared through the native announcement, end-game effects and overlord dialog. The host queues native stage completion callbacks for adoption on a common frame; network activity ends only at the dialog-to-results transition. Offline stage callbacks keep their original behavior. Completed-save cleanup still runs once a winner is confirmed, and results/menu input becomes private after the cinematic.

The board camera snapshot remains valid during victory even when there is no current turn. Victory startup and shared stage callbacks also retain frame-scoped deterministic randomness. These changes supersede the earlier notes about detaching before victory playback. No build-number change was requested; all peers must use the updated executable.

Set WRATH_TEST_TEMPLE_VICTORY=1, WRATH_TEST_MATCH_WINNER to a zero-based winning seat, and WRATH_TEST_VICTORY_SYNC=1 with tools/test_online_menus.py. The fixture compares stage event/frame sequences, camera adoption samples, native player result values and independent results/menu navigation. The camera diagnostic deliberately offsets client camera targets before adoption each victory frame.

Verified locally: two-player ending matched all three native transitions (frames 830, 1728, 1729), 75 camera samples and native scores, then permitted host-only menu navigation. Four-player ending with Player 4 winning also passed identical transition frames and camera samples across all four peers, with deliberate client camera offsets corrected, matching results and independent menus. No crash or network failure occurred. These checks used direct-IP loopback; remote Internet timing was not tested. Both installed game copies were updated; task-owned diagnostics were removed.

### Combat intro skip permissions (1.1.2 follow-up)
Both input-query branches in ICameraIntro::Tick now check the agreed primary fighter roster before accepting Select/Back skip commands. The native all-controller loop previously allowed spectators to skip AI-versus-AI intros. Connected human fighters are eligible by native controller stream (lobby seat XOR 2); spectators, a spectating host, AI fighters and unknown/uninitialized primary rosters grant no online skip permission. Offline behavior and pause/menu controls are unchanged. Regeneration hooks preserve both guards.

Verified four-endpoint permission tests for two human fighters (seats 2/3, host spectating), one human/one AI and two AI fighters. All endpoints accepted exactly the eligible native streams and rejected other/invalid streams. A two-copy native combat run passed 300 matching input/timing, health, articulated physics and visible-pose frames. These were local transport tests. Both installed copies were updated, version remains 1.1.2; task-owned diagnostics were cleaned.


### AI movement outline resources on clients (1.1.2 follow-up)
The existing board snapshot synchronized movement tile membership and fade/visibility flags, but the native AI selection also builds a separate triangle-list outline resource. A client could match all scalar tile checks and track the AI camera while retaining a missing or stale local outline buffer. Native BuildOutlineRenderData now captures pointer-free outline vertices, 16-bit indices and origin values. A bounded, chunked sparse-delta phase carries that geometry; clients recreate their own native triangle-list handles and repair native local replacements before rendering. GPU handles and guest pointers remain local. Unchanged geometry sends only its small phase header.

Validation: four actual network endpoints passed full, sparse, chunked, empty and resized outline payloads. A replay with a host, two human clients and one native AI passed 1,805 board frames with zero board mismatches, 16 matching AI range samples and matching camera samples. Each client recovered 51 deliberately deleted outline buffers, including seven deletions during visible AI move previews. The buffers were deleted through the native triangle-list API and recreated from matching host geometry. The initial preparation-only experiment did not cover the AI's separate outline resource and was replaced by geometry synchronization; its temporary diagnostics were removed. A subsequent menu-driven attempt timed out before gameplay, so the validated replay used isolated launch pages from the earlier successful lobby fixture. These are local tests, not remote Steam certification.

Repeat with tools/test_ai_presentation.py, or tools/test_ai_outline.py --source <owned completed lobby diagnostic> --output <fresh diagnostic folder>. WRATH_TEST_AI_RANGE_PREPARE enables native buffer-loss injection. Version remains 1.1.2; all peers must use the updated executable because the board protocol adds an outline phase. Both installed copies were updated and task-owned diagnostics were cleaned.


### Correct native outline stride and capacity after combat
The supplied Host.log ends with [ONLINE OUTLINE] invalid native geometry counts 2304/4608 after the combat-to-board reload. The previous outline synchronization used 44-byte vertices, mistaking renderer metadata for a stride. Native _OutlineInsertSide advances by 24 bytes. That incorrectly limited capture to 2,181 vertices and stopped the host on a valid larger outline; clients then lost the host connection. Capture, payload sizing, index placement, validation, buffer restoration and diagnostics now all use the native 24-byte stride / six words per vertex. The actual buffers hold 4,000 vertices and 8,000 indices.

Validation: tools/test_outline_capacity.py sends the reported 2,304/4,608 outline and the exact 4,000/8,000 limits through native capture, network adoption, buffer deletion/recreation and GPU upload. Adjacent buffer guards remained intact and 182 board frames matched. An isolated native Fire Giant/Aenna fight then completed its combat-to-board return with no crash/disconnect and 215 matching post-return frames. Both size cases were repeated successfully after returning to the board. The matchup and capacity injections are enabled only by explicit diagnostic environment variables. Test connections were local direct IP; the host log's Steam error followed the local host failure, rather than causing it.

Both installed executables were updated, still version 1.1.2. The sharing copy's SaveData remained completely empty, and personal saves and supplied logs were retained. Only task-owned diagnostics were removed.


### Steam client latency at unequal frame rates (1.1.2 follow-up)
Normal rendering FPS did not rule out queued presentation delay: the host retained a frame-count lead negotiated at 60 Hz, which represented substantially more time on a slower client. Live-mode host backpressure now bounds that lead using measured shared-frame cadence and the negotiated round trip, retaining at least two frames in flight. Protocol input timestamps/lookahead remain fixed; only the allowed host lead changes. Legacy deterministic input behavior is unchanged. A rate-limited ONLINE LATENCY diagnostic reports the effective lead.

The latency benchmark now optionally routes through the actual encrypted Steam local adapter, with an artificial network-delay relay. With 94 ms simulated RTT, a fast host and a client delayed 33 ms per frame, average client-observed guest input age dropped from 472 ms to 146 ms, with unchanged measured throughput (149 frames per seven seconds). An evenly paced slower host/client case measured 141 ms. Three endpoints with injected stalls completed without a network failure, measuring 179/184 ms on the two client views. These are controlled local measurements, not a guarantee for remote internet conditions; real round-trip and rendering delay remain.

Validation: incremental main executable/endpoint builds passed; encrypted Steam native combat matched 300 input, timing, health and full-pose frames without mismatches. Native board outline capture/recovery passed 188 matching board frames, both reported and maximum geometry sizes, and intact buffer guards. Four-endpoint combat pause permission and delayed board-load protocol tests passed. Both installed main executables were updated; version remains 1.1.2. The existing Steam helper was retained. Personal saves/settings and supplied logs were preserved; sharing SaveData stayed empty. Task-owned diagnostics were removed, retaining incremental build caches.


### Correct Steam FPS regression in 1.1.3
The previous adaptive lead calculation was unsafe: it divided startup RTT by total elapsed tick duration, which includes waiting for downstream phases and completion acknowledgements. Network waits therefore reduced the permitted number of in-flight frames, which starved the stream and caused still longer waits. The synthetic small-payload latency benchmark did not reveal the severe native live-input performance loss. The previous claim that the latency adjustment preserved gameplay throughput is superseded by this finding.

Removed that adaptive shrink and restored the negotiated RTT/60-Hz lookahead as the completion-ACK window. Fresh-input adoption, client catch-up, bounded ring storage, shared timing and state verification remain in place. This prioritizes restoring frame throughput; it does not claim the prior 150-ms latency result for a slower client, and remote/slower peers may still have noticeable input delay. Version stays 1.1.3.

Regression coverage now includes live-input native board and combat streams through the encrypted Steam adapter plus a loopback propagation-delay relay (94-ms injected RTT; roughly 125 ms observed by startup probes). Native board throughput improved from 13.43 to 45.54 FPS; 363 post-fix board frames matched, including reported-size and maximum-size outline recovery with intact guards. Native live-input combat improved from 13.82 to 50.12 FPS; 600 input/timing/health/full-pose frames matched. Later combat arena audit differences were reported separately and are not covered by the full-pose success. Three-player delayed Steam testing with a deliberately slow client and periodic stalls completed without network failure at 21.39 FPS. The delayed board-load protocol case also passed.

The first board baseline attempt failed before network initialization because the test relay connected before the host listener existed; its connection startup now retries within a bounded interval. The repeated baseline completed successfully. The test adapter supports WRATH_TEST_STEAM_RTT_MS, and the outline test accepts --steam-proxy, --frames and --output with measured throughput. Live-input combat requires at least two distinct report hashes (neutral and scripted action); the scripted non-live test still requires three. These are controlled local measurements, not remote Internet certification.

Both installed game executables were updated and SHA-256 checked, still 1.1.3. Personal saves/settings and supplied logs were retained; the sharing copy SaveData remained empty. Task-owned baseline binaries, test saves, logs and captures were removed after validation; incremental build caches were retained.


### Host startup port conflict (1.1.5 follow-up)
The supplied Downloads/last-run.log reports [NET LAB] FAILED: group bind/listen socket-error=10048 frame=0, with gameplay port 50442. The Steam host allocated its lobby with bind(0) and assumed the adjacent port would remain free for the replacement gameplay worker. It never checked or reserved that adjacent port. That port can already belong to another listener or an ephemeral outgoing connection; the failure occurred before the gameplay handshake.

A shared port helper now binds the lobby and gameplay lane exclusively before opening/publishing the lobby. Automatic Steam backends select a checked pair in 20000..29999, below Windows' default ephemeral range. The gameplay socket stays bound (not listening) until the lobby thread finishes, then closes for the replacement worker. Cancellation/error cleanup releases both. Direct IP validates/reserves its requested pair too and reports a port conflict at lobby creation instead of starting an unusable match. The lobby, group client and Steam backend connector share an explicitly bound outgoing-socket allocator that excludes the relevant backend ports, including during early retry connections. The gameplay handoff still releases/rebinds its reserved socket; this does not claim an atomic cross-process socket transfer.

Validation: main executable, Steam helper, endpoint and new wrath_online_ports_regression target built successfully. The regression reproduces a free lobby/occupied adjacent game port, checks automatic fallback and no leaked first socket, exclusive reservation against wildcard binding, early nonblocking adapter retries, real game listener handoff/data transfer, sixteen separate room pairs, fixed-port reuse and invalid-port rejection. The first version used blocking refusal probes and was changed to bounded nonblocking probes. Two-, three- and four-endpoint agreement cases passed. An isolated native four-seat/two-human/two-bot lobby routed through the actual encrypted Steam adapter started successfully, kept the persistent windows and both-player input, and completed 976 matching board frames with no crash/network failure. These are local adapter tests, not separate-PC Steam certification.

Both installed game executables and Steam helpers were updated and hash-verified. Version remains 1.1.5. Personal saves/settings and the supplied log were preserved; the sharing SaveData remained empty. Only task-owned diagnostic saves, captures and logs were removed, retaining incremental build caches.


### Receiver-aware host pacing without reducing the flight window (1.1.5 follow-up)
Explored the remaining client input delay after the FPS rollback. The safe approach keeps the original negotiated completion-ACK flight window intact and changes update production pacing instead. Live clients report their measured processing duration, excluding blocking transport calls and client pacing sleeps. A compact WUSC completion record adds one bounded timing word to the existing frame/count/digest check. Its high bit indicates that the client was already waiting for host data. Legacy deterministic input and explicit WRATH_NET_LEGACY_PACING diagnostics continue to use WUST; the host recognizes both record sizes, including prefetch and terminal drains.

The host uses a nine-sample median and smoothing for each connected client's active work, then paces to the slowest sustainable client. Isolated loading/OS stalls are rejected as rate estimates, including even-sized startup sample sets. An existing render backlog permits a bounded ten-percent drain adjustment; a client already waiting for host data suppresses that drain. Network waits never become the work estimate and the network window never shrinks, preventing the previous RTT/window feedback collapse. The host still samples fresh input, clients still consume queued frames without adding a sleep, and state verification remains enabled. Disconnected seats are excluded and timing history resets at each scene session.

Controlled A/B tests use the same new endpoint binary with --legacy-pacing for the old behavior. Through the real encrypted Steam local adapter and 94-ms injected RTT, a deliberately slow renderer retained 21.29 FPS in both runs while its last 60-frame guest input-age window improved from 469.55 to 197.93 ms. The cumulative mean including initial backlog drain improved from 471.55 to 235.35 ms. With a one-millisecond timer matching the native game's timer behavior and a 33-ms client workload, throughput was 29.09 FPS before / 29.30 after; the last window improved from 351.03 to 200.80 ms (cumulative 344.05 to 207.82 ms). These measure local sampling-to-authoritative-input consumption, not physical button-to-photon latency on a remote PC.

Three-player testing with periodic 250-ms stalls retained 21.29 FPS, no network failure and approximately 207-ms input age on the deliberately slow client. A client recovering from that workload returned to 60.10 FPS, with a final guest window of 129 ms. A deliberate one-second startup stall also recovered to 60 FPS without an artificial low-FPS tail. The benchmark now reports both cumulative and recent-window latency, supports repeatable warmup, prior-pacing comparison, realistic timer resolution, workload recovery and startup stalls.

Native live-input validation through encrypted Steam plus injected 94-ms RTT: the board passed 601 matching frames at 46.97 FPS, including outline buffer recovery at reported and maximum sizes with intact guards. Combat passed 600 input/timing/health/full-pose frames at 49.31 FPS. Separate arena audit differences at later checkpoints remain outside this pose check and are not claimed fixed here. Eleven endpoint cases passed covering 2/3/4-player agreement, client end-turn, four-player combat pause permissions, early board loading, host-first combat loading and final-check draining. A full native lobby -> board -> combat -> board test then passed all three scene sessions, corrected early battle arrival, retained persistent windows and matched 191 post-return board frames with no crash/disconnect. The delay relay now carries both adjacent lobby/game lanes so the scene-handoff test exercises both adapter paths.

Both installed main executables were updated; version remains 1.1.5, and all peers need this executable because live completion records now include timing metadata. The existing Steam helper is unchanged. Personal saves/settings and supplied logs were preserved; sharing SaveData stayed empty. Task-owned test executables, diagnostic saves/logs/captures were removed and incremental build caches retained. These are controlled local tests; remote Internet latency still applies.


### Fix inherited gameplay reservation and release 1.1.6
The supplied log reserves Steam lobby/game ports 24878/24879, launches the Steam helper immediately afterward, then fails group bind/listen with WSAEADDRINUSE (10048) at frame zero. The previous paired-port fix left its reservation socket inheritable. The helper starts with handle inheritance enabled to preserve logs, so it could keep a hidden reference to the gameplay reservation after the lobby closed its own handle. That makes the intended close/rebind handoff fail for as long as the helper lives.

All lobby/game/Steam-adapter sockets now use the shared WSASocket factory with WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT. Accepted sockets explicitly clear HANDLE_FLAG_INHERIT too. Log handle inheritance remains intact. The checked adjacent-port reservation and source-port exclusions remain in place; the host listener also logs the failing port/error and closes its socket on setup failure. The prior receiver-aware latency pacing is retained.

The expanded native port regression launches a real live child with inheritance enabled: the old inheritable socket reproduces the blocked-port failure until that child exits, while the private socket permits immediate rebinding with the child still alive. A separate check starts the actual Steam helper through wrath_steam_request after reserving the port, closes the parent's reservation, opens the gameplay listener and successfully pings the still-running helper again. Existing occupied-adjacent-port, early retry, sixteen-room reservation/reuse and native data-transfer checks also pass.

Validation: final main/helper/endpoint/port-regression builds passed. Two-, three- and four-endpoint agreement passed. An isolated native Steam-adapter lobby with the reported faction order, four seats/two humans/two AI and Mega mana started successfully and matched 926 board frames without crash/network failure. A final encrypted Steam live-input combat test matched 300 input/timing/health/full-pose frames and arena audit samples. These were local adapter tests, not separate-PC Internet certification.

The menu build label and executable file/product versions are now 1.1.6. Both installed main executables and Steam helpers were updated and hash-verified. Restart game instances to discard any helper/socket references inherited by the previous executable. Personal saves/settings and the supplied log were preserved; sharing SaveData remains empty. Task-owned diagnostic saves/logs/captures were removed and incremental build caches retained.


### Synchronize freeze controls and separate ice-shell presentation (1.1.6 follow-up)
Reported matchup: Epothos Light Chaos Juggernaut Adept versus Aenna Light Order Ogre Mage. The previous full-pose snapshot omitted native freeze/control timers, freeze activation/fade and the separate frozen-mesh renderer. A controlled reproduction applied the real native freeze status to the host Juggernaut at frames 180 and 360. The old pose/input/health checks still passed 600 frames while the host's freeze flag became active and the client's flag remained off. This demonstrated that those checks did not cover the reported frozen-but-moving/turning presentation.

The pose header now includes bounded pointer-free freeze timer/tick values, the associated control timer, native freeze visual activation/fade, and the ice-shell renderer's matrix/opacity. Client adoption invokes local native freeze visual transitions on activation changes, restores exact host timing, and updates its own frozen-mesh renderer through native setters. Host pointers, handles and mesh resources never cross the wire. The unused initial fade-duration field is normalized only while inactive, avoiding allocator-dependent snapshot data. The header changes from 29 to 51 words; skeleton/topology and payload size checks use the new header constant. Character layout checks gate access to the native control fields.

Validation: the requested native matchup passed 600 frames directly, including repeated freeze/thaw. A second test used the encrypted Steam local adapter plus 94-ms injected RTT and deliberately cleared client freeze state and corrupted the ice-shell position/rotation at frames 210 and 390. All 600 input/timing/health/full-pose/freeze-presentation frames matched, 40 sampled freeze states agreed (10 frozen and eight later thawed), both native applications and both client corruptions were exercised, and throughput was 49.36 FPS. A normal Fire Giant/Aenna combat also passed 300 frames at 47.47 FPS without the freeze fixture. Arena audit samples matched in both final tests. These were controlled local adapter tests, not a recording/replay of the user's exact remote fight.

The diagnostic injection and trace are enabled only by WRATH_TEST_COMBAT_FREEZE; normal gameplay adds no fixture actions/logs. tools/test_netlab.py validates the freeze trace and recovered drift when that fixture is enabled. The source and both installed main executables were rebuilt and hash-verified, still version 1.1.6. All players need the updated executable because the pose header changed. The existing Steam helper and pacing fix remain intact. Personal saves/settings and supplied logs were preserved; sharing SaveData remains empty. Task-owned test saves, captures, binaries and logs were removed while incremental build caches were retained.

## Client camera frame pacing (2026-11-10)

Client playback previously skipped pacing whenever any host data was queued. TCP batching could therefore produce alternating long waits and near-zero frame intervals even when both peers calculated the same camera positions. Client pacing now schedules from completion of the preceding frame, with a 60 Hz ceiling and a bounded 15 ms interval while catching up. It does not feed the shared elapsed timestep back into pacing, and pacing waits remain excluded from client-work feedback. Wire messages and gameplay authority are unchanged.

`tools/test_client_frame_pacing.py` compares the old behavior against the fix using 50 ms RTT and 40 ms packet batching. Verified 355 sub-5-ms intervals before versus zero after; frame-spacing standard deviation decreased from 20.37 ms to 3.63 ms, with approximately 60 simulation FPS in both runs. Measured client input age increased from 113.2 ms to 125.3 ms in this synthetic case. A slow-client recovery run returned to 60 FPS. The timing regression now compares shared simulated duration and timestep digest, rather than requiring independently measured wall-clock durations to be textually identical.

`tools/test_board_camera_follow.py` replays a diagnostic online board, selects on the client turn, and pans the cursor/camera. The final run checked 688 common frames with no board-state divergence or crashes. It is not an end-to-end real-internet movement-smoothness test. Diagnostic results and pre-update executable backups are in diagnostics/camera-pacing-final. The verified executable was copied to both the Documents personal game and the F: shared testing game; saved data and settings were retained.

## Client rejection cue during AI turns (2026-11-10)

The client now suppresses only the native strategy rejection sound set (world manager + 0x137C) while the current player has a native AI controller. Active network membership and board mode are required. Human turns, the host, offline play, combat and all other sound sets retain their native behavior. The sound wrapper preserves the native seven-argument return ABI. This is a targeted mitigation for a reported spectator beep; the original unsolicited beep was not reproduced, and its initiating cause is not confirmed.

Validation: wrath_board_sound_regression passed ten cases, including native-call forwarding, the suppressed return value and stack cleanup. tools/test_ai_board_sound.py passed 1,310 common board-state samples with zero differences and no crashes/network failures while exercising AI sound activity. A separate pre-change four-seat replay covered both AI seats and 2,588 matching board frames without reproducing the rejection cue. Diagnostics and previous installed executables are in diagnostics/ai-sound-guard-final. Both personal and shared executables were updated and SHA-256 verified; saves and settings were preserved. Retest the reported idle-client AI turn in the real session to confirm the symptom.

## Authoritative teleport target feedback (2026-11-10)

A client teleport report described a rejection message followed by a successful teleport. The native spell error text, target tile and fade/clear state were omitted from the existing synchronized spell caption fields. A real menu replay showed host/client warning disagreement (the host displayed a protected-citadel warning while the client did not); it did not reproduce the exact reported wording. The world snapshot now includes bounded 512-byte text and four render scalars. Clients retain their own native string allocations and adopt host feedback alongside the authoritative board state. Spell validation, mana and targeting rules are unchanged. The snapshot grows from 3,833 to 3,965 words, within the existing 4,096-word limit; both peers need this build.

Validation: the final native fixture validated both teleport stages, selected creature tile 117 and empty destination 93, and completed the same arrival on host and client. All 771 common board samples and 51 target-message samples matched. Deliberately stale client rejection text was repaired; a host warning displayed on both peers and native ClearError cleared both. Two-, three- and four-peer protocol tests passed with checks at the new snapshot boundaries. An earlier click replay missed its menu and was not counted as a teleport pass. The stable final fixture exercises native callbacks, not the user's exact mouse sequence.

The tested executable was copied to the personal Documents game and shared F: testing game, with matching SHA-256 hashes. Prior executables, screenshots, logs and results are under diagnostics/teleport-message-verified; protocol results are under diagnostics/teleport-message-protocol. Saves/settings were retained.


## Victory voice mismatch investigation (2026-11-10)

Reported on both peers for Player 1: near-victory and victory speech differs from the caption, sometimes sounding like Bonus Gallery. Not reproduced or fixed yet. Fresh and reused-announcement fixtures request native IDs 300 and 366 and decode matching archive clips on both peers. The reused fixture first plays ID 198 (Bonus Gallery); it does not substitute that clip for later announcements. Archive hashes match the personal root cache and both personal online caches. This does not establish that every audio block in a real, longer match is correct.

Opt-in WRATH_TEST_VICTORY_VOICE logs native requests and ADPCM block-128 fingerprints. Separate WRATH_TEST_VICTORY_VOICE_FIXTURE injects test announcements; normal gameplay does not. tools/test_victory_voice.py --source ai-sound-before --output <fresh-folder> runs isolated peers and checks turn, Bonus Gallery, near-victory and victory identities. Logs, PCM and passing identity results are in diagnostics/victory-voice-reuse. Build succeeded. No behavioral fix or installation update was made for this report. A recording with mismatched speech and visible caption is needed to identify the remaining real-match trigger.


## Save-data editor verification (2026-11-11)

Complete profile copy/rename now preserves both battle and campaign sessions. Individual armies, battles and campaigns can be renamed/copied/deleted on unloaded profiles. Slot limits, active-profile binding, native name-derived folders and Escape/RMB cancellation are covered. Native copied battle and campaign resumption passed. Simulated write failures preserve original files and loaded state. See diagnostics/save-editor-verified/REPORT.md for evidence and limits; this is a local save-editor change, not a new fix for the unresolved victory voice report.
