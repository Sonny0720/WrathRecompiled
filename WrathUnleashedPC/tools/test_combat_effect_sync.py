"""Validate actual host/client effect replay traces from test_netlab.
Run with WRATH_TEST_ATTACK_FX=1, WRATH_TEST_COMBAT_SYNC_AUDIT=1,
and --group --authoritative --pose-only --combat-stress --steam-proxy.
This checks presentation events, not summoned-actor or hazard lifetimes.
"""
import argparse
import collections
import json
import re
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("directory", type=Path)
parser.add_argument("--generic", action="store_true", help="check captured attacks without requiring the Fire Giant fixture")
args = parser.parse_args()
host = (args.directory / "host/run.log").read_text(errors="replace")
client = (args.directory / "join/run.log").read_text(errors="replace")
starts = [tuple(map(int, row)) for row in re.findall(
    r"COMBAT IMPACT HOST\] frame=(\d+) kind=(\d+) message=(\d+) instance=(\d+)", host)]
confirmed = [tuple(map(int, row)) for row in re.findall(
    r"confirmed frame=(\d+) kind=(\d+) message=(\d+) owner=\d+ matched=1 instance=(\d+)", client)]
comparison = json.loads((args.directory / "comparison.json").read_text())
# The launcher stops peers sequentially; ignore the host shutdown tail beyond
# the requested common comparison window, never infer coverage from arrivals.
last_frame = comparison["compared_frames"]
expected = collections.Counter(row for row in starts if row[0] <= last_frame and row[2] in (4, 8, 12, 15))
missing = list((expected - collections.Counter(confirmed)).elements())
coverage = sorted({row[1] for row in expected})
# Native aliases/unavailable resources need not allocate distinct processors.
required = set() if args.generic else {1, 3, 5, 6, 7, 8, 9, 12, 13}
bad_effects = len(re.findall(r"COMBAT IMPACT.*matched=0", client))
cameras = re.findall(r"COMBAT RESULT CAMERA.*matched=(\d)", client)
updates = sum(row[2] == 256 for row in confirmed)
comparison = json.loads((args.directory / "comparison.json").read_text())
result = dict(compared_frames=last_frame, start_events=sum(expected.values()), missing_start_events=missing,
              covered_kinds=coverage, missing_kinds=sorted(required-set(coverage)),
              bad_effect_confirmations=bad_effects, emitter_position_updates=updates,
              camera_samples=len(cameras), camera_mismatches=cameras.count("0"),
              fighter_test_passed=comparison["passed"],
              hazard_mismatch_frames=comparison.get("hazard_mismatches", []))
parameters = re.findall(r"FX PARAMETERS CLIENT\] frame=(\d+).*?initialized=(\d+)", client)
parameter_checks = re.findall(r"FX PARAMETER CHECK\] frame=(\d+).*?matched=(\d)",client)
result["parameter_checks"] = len(parameter_checks)
result["parameter_mismatch_frames"] = [int(f) for f,ok in parameter_checks if ok != "1"]
result["nondefault_host_parameters"] = sum("scale=3F800000 mods=3F800000,3F800000,3F800000,3F800000" not in line for line in host.splitlines() if "[FX PARAMETERS HOST]" in line)
result["initialized_effect_checks"] = len(parameters)
result["uninitialized_effect_frames"] = [int(f) for f, ready in parameters if ready != "1"]
result["passed"] = bool(not result["parameter_mismatch_frames"] and (not result["nondefault_host_parameters"] or parameter_checks) and not result["uninitialized_effect_frames"] and expected and required <= set(coverage) and not missing
    and not bad_effects and cameras and "0" not in cameras and updates
    and comparison["passed"])
(args.directory / "effect-sync-result.json").write_text(json.dumps(result, indent=2)+"\n")
print(json.dumps(result, indent=2))
raise SystemExit(0 if result["passed"] else 1)
