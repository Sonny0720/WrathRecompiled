# Steam lag investigation — 2026-11-16

Reviewed frame samples from both supplied recordings (21:29:45 and 21:32:04) and preserved the supplied last-run.log. The first recording's sampled FPS ranges from 20 to 37; GPU use is about 20–31%. The second includes combat and strategy-board scenes. Low GPU utilization does not establish CPU utilization or prove which process caused a stall.

The client log contains startup slowest-peer RTT measurements of 94–828 ms across sessions. These are startup samples, not continuous ping measurements, and cannot be assigned precisely to video timestamps from this log alone. A current process snapshot showed two clang++ compiler processes each consuming approximately one CPU core. That proves concurrent compilation at inspection time, not the cause of the earlier recordings.

## Confirmed defect and correction

The 24-frame input scheduling cap was also limiting the asynchronous confirmation pipeline to about 27 frames. At 828 ms RTT that throttles a fast host and client to roughly 29 updates/s even without rendering. The confirmation budget now covers negotiated latency at 60 Hz, bounded below the 64-entry storage ring with four spare slots. Input scheduling and state validation remain intact. Low-latency sessions retain their existing behavior.

Startup latency now uses the median of each peer's three probes, then the slowest peer's median. One post-load scheduling/relay stall therefore cannot set an inflated pacing baseline for the entire session. Injected startup probes of 125,125,812 ms correctly selected 125 ms and maintained about 60 updates/s. Genuine high latency remains represented by multiple slow probes.

Periodic [ONLINE CLIENT] diagnostics report frame rate, average local processing time, total network/pacing wait time, queued frame starts, and the startup RTT. Waiting time includes deliberate frame pacing; it is not a pure network latency measurement. This permits better diagnosis of the next real-match log.

## Measured results

- Old endpoint, 828 ms simulated RTT: 29.05 updates/s; steady client input response about 878 ms.
- Corrected endpoint, same simulated RTT: 59.14 updates/s; steady client input response about 932 ms.
- Corrected encrypted Steam transport, 828 ms: 58.89 updates/s; steady client input response about 900 ms.
- Corrected encrypted Steam transport, 95 ms: 60.08 updates/s; steady client input response about 170 ms.
- Four-player encrypted Steam transport, 828 ms plus periodic peer stalls: 53.99 updates/s without reported state failure.
- Two/four-player load and result lifecycle protocol checks passed.

These are transport measurements, not a claim that all full-game scenarios render at 60 FPS. A larger safe in-flight window prevents RTT from reducing throughput; it does not remove the underlying round-trip input delay. Cumulative benchmark latency averages include neutral startup reports at high RTT and are not used here; steady last-window samples are used.

Compact results: tests/results/steam-lag-2026-11-16.json. Full-game verification and installed hashes are added there when complete.

Concurrent compilation can compete for CPU, memory and storage. A repeat remote match with the other compilation paused is the useful controlled comparison. Neither the recordings nor this client-only log establishes that the other GPT task was the sole cause. No unrelated process was stopped.

Final native combat: 900 synchronized frames in E_Lava_2, LOgod versus DOgod, with 828 ms simulated RTT and 40 ms batching through encrypted Steam transport. Simulation averaged 51.48 updates/s with two local game processes. Fighter state, articulated pose, arena, camera and effect verifiers passed. Both personal/shared 1.2.9 copies installed and SHA-256 verified: 4e6f97ba0c6766c6606afe4f9692c70af2ef75f5af495445490a65fbc9d9a689
