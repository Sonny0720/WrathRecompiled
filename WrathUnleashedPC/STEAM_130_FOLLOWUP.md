# Build 1.3.0 follow-up

Both supplied match logs recorded Steam timeout reason 4001 with remote receive age 25.7 seconds and relay receive age 0.1 seconds. The host continued with AI takeover; neither log records a synchronization rejection or crash at this disconnect. This does not identify Wi-Fi, the ISP, or Steam as the underlying cause.

Strike and block flashes now receive continuous authoritative transforms, and effects are adopted after the confirmed creature pose. The final test checks a moving strike across eight frames without replaying its start event. The lava fireball map projectile also receives authoritative position and activation updates after a drift was reproduced.

Steam now reduces both send-rate clamps to 64 KiB/s after two seconds without incoming data/credit on a busy connection, restoring 2 MiB/s when progress returns. The prior fixed high retry rate produced ACK sequence decoding errors after a simulated 35-second packet blackout. Increasing the timeout alone did not resolve that full-game reproduction; retry backoff did. Steam's timeout is now 60 seconds, with the game's wait budget longer than that. Genuine prolonged outages still disconnect.

Final verification: 600 full combat frames through encrypted Steam socket pairs with 95 ms simulated RTT and a 35-second packet blackout. Inputs, timing, health/state, articulated poses, moving strike updates, and final arena hazard checks passed. A separate recovery run completed synchronized post-battle reload on both peers at frame 882. Two/four-player result and reload protocol checks passed. The normal transport benchmark reached 60.04 updates/s; this is not a full-game rendering FPS claim or a real remote Steam certification.

Detailed results and build hashes: tests/results/steam-130-followup-2026-11-16.json. Failed reproductions and supplied logs are retained under diagnostics/followup-130*.
