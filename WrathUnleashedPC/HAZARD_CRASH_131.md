# Combat client exit in 1.3.1

The supplied client log ends with `[COMBAT POSE] hazard identity mismatch`, immediately followed by the Steam bridge reporting that its local game socket closed. This is a game-side fatal validation, not evidence of a Steam timeout. The host's existing disconnect handling replaces the lost player with AI.

The recent lava fireball synchronization incorrectly included transient projectile allocation IDs in the strict static-map identity comparison. Those IDs can differ between PCs. Lava records now use a per-class ordinal within the creation-ordered live registry. Static hazards are located by type and map ID rather than assuming identical mixed-array indices; their strict membership and identity checks remain. A temporarily missing transient projectile is tolerated until a subsequent census, instead of terminating the match. This does not add authoritative creation of missing native projectiles or certify identical transient lifetimes.

An encrypted Steam-proxy regression with 95 ms simulated RTT completed 600 combat frames. At frame 350 the fixture changed a client's projectile allocation ID and reordered its census; both projectile transforms matched afterward. At frame 351 it omitted a client projectile for one frame; combat continued. Creature state, input, timing, articulated poses, and final arena hazard checks passed.

The build remains 1.3.1. Both peers must use the updated executable because the transient hazard identity convention changed. Original log and pre-change source are retained in diagnostics/hazard-crash-131; compact results are in tests/results/hazard-crash-131.json.
