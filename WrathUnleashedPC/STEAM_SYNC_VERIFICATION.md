# Steam synchronization verification — 2026-11-16

Build: revised 1.2.9. Both players must use the newly installed executable; the executable hash identifies this revision.

## Repairs

Replicated combat effects now include native particle size and four programmable effect controls, applied after particle initialization. Size changes use the native propagation routine so existing particles receive the change. Added 33 previously omitted attack, charge-up, shield, teleport, and status resources to host-confirmed effect replay. Existing fighter pose, particle initialization, arena-crystal, camera, and board sound corrections remain in place.

The pause protocol regression was repaired to allow initial neutral live input before remote reports arrive and to complete frame acknowledgments. This changed the test, not gameplay pause behavior.

## Coverage

- Baseline: all 27 numbered retail arenas passed 600 frames each through encrypted Steam proxy transport, with 95 ms simulated RTT, 40 ms batching, and 100 ms periodic stalls.
- Revised build: nine creature pairings across all nine arena themes passed 1,200 frames each. Exact fighter animation/pose checks, arena checks, 172 effect starts, 6,092 effect parameter confirmations, 5,782 emitter updates, and 10,842 final rendered-camera comparisons passed.
- Dedicated Fire Giant/freeze/parameter fixture: 1,200 frames, 1,539 parameter checks, including 23 non-default host parameter observations, passed. Freeze/thaw state was corrected after deliberate client drift.
- Protocol suite: 46 of 47 original cases passed; the remaining pause fixture passed after the test corrections above. Coverage includes 2–4 players, disconnects, wrong builds, load transitions, and state validation.
- AI board: 1,458 matching board rows, 1,460 matching rendered-camera samples, and 15 identical confirmed selection/movement sound events.
- Transport benchmarks: about 60 updates/s at both 95 ms RTT with 40 ms batching and 200 ms RTT with 80 ms batching. Measured client input response was approximately 198 ms and 343 ms respectively. These are endpoint transport measurements, not full-game FPS claims. A 20 ms client-work test sustained about 48 updates/s without adding an extra frame-budget delay.

The native battle transition result, installation hashes, and cleanup totals are stored in `tests/results/steam-sync-2026-11-16.json` and `tests/results/cleanup-2026-11-16.json`.

## Limits

This is substantial local regression coverage, not proof that every synchronization issue is eliminated. The Steam transport tests use locally owned encrypted socket pairs with simulated delay/stalls; they do not reproduce every remote Steam relay path, wireless loss pattern, or player action combination. Effect event/parameter and animation comparisons do not establish pixel-identical evolution of every individual particle. Network round trips still affect client response time. A real remote Steam match is required to confirm behavior on the affected PCs and connection.

## Rebuild after cleanup

Generated diagnostics, logs, caches, and build outputs were requested for removal after installation. Source, tests, real saves/settings, original game data, and the two playable copies are retained. Recreate build outputs with `cmake -S . -B build` followed by `cmake --build build --config RelWithDebInfo --target WrathUnleashedPC wrath_netlab_endpoint --parallel 4` (Visual Studio 18 2026 was used).

Final lifecycle test passed: four players (two humans/two bots), both fighters' pause controls, three synchronized reloads, battle completion, and 161 matching restored board frames. No crash/network failure. Both installed executable hashes rechecked after cleanup. Generated outputs removed; measured F: free-space increase: 31.79 GiB (logical sparse/copy totals are larger).
