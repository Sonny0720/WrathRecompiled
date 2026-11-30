"""Exercise native AI preview/camera presentation with two human clients.

The client test hook deliberately offsets the follow target before adoption.
Human turns use native move/pass commands; the AI uses its ordinary planner.
"""
from pathlib import Path
import json, os, re, subprocess, sys
ROOT = Path(__file__).resolve().parents[1]
OUT = (ROOT / "diagnostics" / os.environ.get("WRATH_TEST_AI_OUTPUT","ai-preview-four")).resolve()
if not OUT.is_relative_to(ROOT/"diagnostics"):raise ValueError("Diagnostic output must stay inside diagnostics")

def verify():
    roles = ["host", "join", "join2"]
    views, ranges, prepared = {}, {}, {}
    for role in roles:
        log = (OUT / role / "run.log").read_text(errors="replace")
        views[role] = {int(f): (int(t), int(ok), int(selector), int(preview), x, z)
            for f,t,ok,selector,preview,x,z in re.findall(
                r"\[AI PRESENTATION\] frame=(\d+) turn=(\d+) camera=(\d+) selector=(\d+) range=(\d+) target=([\d.-]+),([\d.-]+)", log)}
        ranges[role] = {int(f): (int(t), int(ok), int(visible), int(active))
            for f,t,ok,visible,active in re.findall(
                r"\[AI RANGE\] frame=(\d+) turn=(\d+) matched=(\d+) visible=(\d+) active=(\d+)", log)}
        if role!='host':
            rows=re.findall(r"\[AI OUTLINE REPAIR\] frame=(\d+) matched=(\d+) vertices=(\d+) indices=(\d+)",log)
            prepared[role]=len(rows)
            assert len(rows)>=3 and all(ok=='1' and int(vertices)>0 and int(indices)>0 for _,ok,vertices,indices in rows), "Missing client outline geometry did not recover: "+role
        assert "[NET LAB] FAILED" not in log, role
    common = set.intersection(*(set(views[r]) for r in roles))
    assert len(common) >= 5, "AI turn not exercised"
    assert all(views[r][f] == views["host"][f] and views[r][f][1:3] == (1,1)
               for f in common for r in roles), "AI camera/selector differs"
    assert len({views["host"][f][-2:] for f in common}) > 2, "AI camera did not move"
    common_range = set.intersection(*(set(ranges[r]) for r in roles))
    assert common_range, "AI tile preview not sampled"
    assert all(ranges[r][f] == ranges["host"][f] and ranges[r][f][1] == 1
               for f in common_range for r in roles), "AI movement masks differ"
    assert any(ranges["host"][f][2]>0 for f in common_range), "AI did not show a tile preview"
    ai_preview_frames={f for f in common_range if ranges['host'][f][2]>0}
    ai_repairs={}
    for role in roles[1:]:
        log=(OUT/role/'run.log').read_text(errors='replace')
        repaired={int(f) for f in re.findall(r"\[AI OUTLINE REPAIR\] frame=(\d+) matched=1",log)}
        ai_repairs[role]=len(repaired&ai_preview_frames)
        assert ai_repairs[role]>=3, 'Missing outline repair during actual AI previews: '+role
    result = dict(ai_preview_geometry_repairs=ai_repairs, camera_samples=len(common), range_samples=len(common_range),
                  repaired_geometry_samples=prepared, visible_preview_samples=sum(ranges["host"][f][2]>0 for f in common_range), passed=True)
    (OUT / "ai-presentation-result.json").write_text(json.dumps(result, indent=2))
    print(json.dumps(result, indent=2))

if __name__ == "__main__":
    if "--verify-only" not in sys.argv:
        env = dict(os.environ, WRATH_TEST_AI_PRESENTATION="1", WRATH_TEST_AI_RANGE_PREPARE="1")
        subprocess.run([sys.executable, str(ROOT/"tools/test_online_menus.py"),
            "--players", "4", "--humans", "3", "--bot-difficulty", "2",
            "--native-moves", "--seconds", "60", "--output", OUT.name],
            cwd=ROOT, env=env, check=True)
    verify()
