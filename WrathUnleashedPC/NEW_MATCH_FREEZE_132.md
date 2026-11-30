# New-match freeze investigation, 2026-11-17

Both initially supplied logs were clients. The subsequently supplied host log identifies slot 0 and contains two failed new matches after a completed resumed match. Each failed session starts a fresh Steam helper. The host records repeated SDR errors: forwarding address not set in session, followed by old/duplicate relay sequence rejection despite acceptable end-to-end packet sequence numbers. Clients time out after approximately 60 seconds without host traffic; the host waits for confirmations and then switches to AI. These logs do not establish a game-state desynchronization or that Wi-Fi caused the failure.

Changed pc_steam_broker.cpp to restore k_nSteamNetworkingConfig_P2P_Transport_ICE_Enable_Default, honoring Steam user defaults instead of forcing relay-only networking. The existing 2 MiB/s healthy rate, stalled-connection retry backoff, encryption settings, authentication, and timeout limits remain. Route changes are now logged without peer IP addresses. A previous ICE warning was not sufficient grounds to disable all alternate routes permanently.

Validation: three consecutive 2 MiB encrypted Steam socket-pair stream tests passed on one reused helper, including final replies after half-close. An 8 MiB stalled-receiver test recovered with its queue bounded to 256 KiB. Normal transport pacing at 95 ms simulated RTT reached 60.07 updates/s. These are local checks, not a remote SDR reproduction or proof that an alternate route will exist for these PCs.

Both packages remain build 1.3.2. Both peers need the updated WrathSteam.exe; the lobby build identity includes this helper. Further remote testing is required before claiming the observed relay failure is resolved.

Reference: Steam networking API and route options are documented in the bundled Steamworks SDK 1.65 headers and https://partner.steamgames.com/doc/api/ISteamNetworkingSockets .

Results: tests/results/new-match-freeze-132.json. All three supplied logs are preserved under diagnostics/new-match-freeze-132.
