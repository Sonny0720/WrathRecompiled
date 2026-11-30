"""Client simulation work must consume, rather than follow, its frame budget."""
from pathlib import Path
import json, os, subprocess, sys
ROOT = Path(__file__).resolve().parents[1]
label = "client-frame-budget"
env = dict(os.environ, WRATH_TEST_FRAME_WORK_MS="20")
subprocess.run([sys.executable, str(ROOT/"tools/benchmark_net_latency.py"),
    "--label", label, "--rtt", "95", "--seconds", "10", "--input-latency",
    "--fast-host", "--precise-timer", "--steam-proxy"], cwd=ROOT, env=env, check=True)
result = json.loads((ROOT/"diagnostics"/label/"result.json").read_text())
assert not result["failed"], result
# 20 ms of real work permits about 50 Hz. Adding 15 ms after it caps at 28 Hz.
assert result["simulation_fps"] > 40, result
assert result["last_latency_window"]["p1"]["fps"] > 40, result
assert result["last_latency_window"]["p1"]["guest"] < 300, result
print("PASS: client work counts toward the frame budget without an accumulating backlog.")
