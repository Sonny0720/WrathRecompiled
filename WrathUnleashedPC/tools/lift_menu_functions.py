from pathlib import Path
import sys
import json

project = Path(__file__).resolve().parents[1]
runtime = project.parent / "xboxrecomp"
sys.path.insert(0, str(runtime))
from tools.recomp import config
from tools.recomp.translator import FunctionTranslator

xbe = project.parent / "OriginalGame" / "Wrath Unleashed Xbox" / "default.xbe"
config.configure_from_xbe(str(xbe))
func_db = {}
for info in json.loads((runtime / "tools/disasm/output/functions.json").read_text()):
    start = int(info["start"], 16)
    info["end"] = int(info["end"], 16)
    func_db[start] = info
abi_db = {int(info["address"], 16): info for info in json.loads(
    (runtime / "tools/abi_analysis/output/abi_functions.json").read_text())}

entries = [(0x1B35F0, 0x1B36C2), (0x404150, 0x404523), (0x425878, 0x425896), (0x2C20D0, 0x2C20D8)]
entries += [(0x1C5297, 0x1C5349), (0x1C5319, 0x1C5349), (0x1F48E0, 0x1F49B6)]
entries += [(0x1176F0, 0x117859)]
entries += [(0x4BEAC0, 0x4BEBCC), (0x4BF4C7, 0x4BF533)]
entries += [(0x4C0ED8, 0x4C102C)]
entries += [(0x4C0484, 0x4C04D6)]
entries += [(0x227B20, 0x228246), (0x228730, 0x22895E)]
entries += [(0x220F10, 0x220F55)]
entries += [(0x2246C0, 0x224D45)]
entries += [(0x334BD0, 0x334CEA)]
entries += [(0x205930, 0x206009)]
# Profile Done starts after the preceding callback jump table.
entries += [(0x211970, 0x211D10)]
entries += [(0x21A0D0, 0x21A235)] # Teamfighter player type / hover visuals.
entries += [(0x2F9E80, 0x2F9F80), (0x2FB440, 0x2FB5C0), (0x2FCD10, 0x2FCE30)]
# Stop before switch-table data: decoding it as instructions corrupts flag analysis.
# Existing generated symbols remain; manual dispatch selects these bounded lifts.
corrected = [(0x2F97B0, 0x2F98C8), (0x2F98F0, 0x2F9BC0), (0x2F9C00, 0x2F9E60)]
entries += [(0x1EC8C0, 0x1ECBF0), (0x1ECC20, 0x1ED050)]
# Credits control callback was merged into the preceding initializer by detection.
entries += [(0x1F7FB0, 0x1F8245)]
entries += [(0x1FAF70, 0x1FB33C)] # Gallery callback, before its switch table.
entries += [(0x2237A0, 0x223900), (0x223900, 0x223B09)]
entries += [(0x222500, 0x223758)] # Campaign overview/start callback; tables follow.
entries += corrected
character_recovery = json.loads((project / "tools/character_recovery.json").read_text())
entries += [(e["start"], e["end"]) for e in character_recovery]
corrected += [(e["start"], e["end"]) for e in character_recovery if e["corrected"]]
for start, end in entries:
    func_db[start] = dict(start=start, end=end, size=end-start, name=f"sub_{start:08X}",
                                section=".text", has_prologue=False)
translator = FunctionTranslator(xbe.read_bytes(), func_db, abi_db=abi_db,
                                seh_prolog=0x433844, seh_epilog=0x433898)

source = '#define RECOMP_GENERATED_CODE\n#include "recomp/gen/recomp_funcs.h"\n#include <math.h>\n'
for start, _ in entries:
    body = translator.translate_function(start, func_db[start])
    if any(start == address for address, _ in corrected):
        body = body.replace(f"void sub_{start:08X}(", f"void fixed_{start:08X}(")
    source += body + "\n"
(project / "src/recomp_menu_missing.c").write_text(source, encoding="utf-8")
stub_path = project / "src/recomp/gen/recomp_stubs_unresolved.c"
recovered = {f"void sub_{start:08X}(" for start, _ in entries}
stub_path.write_text("\n".join(line for line in stub_path.read_text().split("\n")
                              if not any(line.startswith(name) for name in recovered)),
                     encoding="utf-8")
print(f"Lifted {len(entries)} recovered functions and bounded corrections")
sound_poll = project / "src/recomp/gen/recomp_0002.c"
poll_source = sound_poll.read_text(encoding="utf-8")
poll_hook = "    { extern void wrath_audio_stop_poll_yield(void); wrath_audio_stop_poll_yield(); }"
if poll_hook not in poll_source:
    poll_source = poll_source.replace("loc_000889D0: ;", "loc_000889D0: ;\n" + poll_hook)
    sound_poll.write_text(poll_source, encoding="utf-8")

# Preserve cooperative waiting on the NV044 progress marker.
progress_path = project / "src/recomp/gen/recomp_0020.c"
progress = progress_path.read_text(encoding="utf-8")
progress_hook = "    { extern void wrath_gpu_context_wait(uint32_t,uint32_t);\n      if(((MEM32(edi)<<2)^MEM32(edx+0x400B10))&0x7C)wrath_gpu_context_wait(edx,edi); }"
if progress_hook not in progress:
    progress = progress.replace("loc_00447E00: ;", "loc_00447E00: ;\n" + progress_hook)
    progress_path.write_text(progress, encoding="utf-8")


# Keep direct calls consistent with manual/virtual dispatch for bounded corrections.
for start, _ in corrected:
    declaration = f"void sub_{start:08X}(void)"
    for generated in (project / "src/recomp/gen").glob("recomp_0*.c"):
        text = generated.read_text(encoding="utf-8")
        at = text.find(declaration + "\n{")
        if at < 0: continue
        finish = text.index("\n}\n", at) + 3
        wrapper = declaration + f"\n{{\n    extern void fixed_{start:08X}(void);\n    fixed_{start:08X}();\n}}\n"
        if text[at:finish] != wrapper:
            backup = project / "diagnostics/recovery-originals" / generated.name
            backup.parent.mkdir(parents=True, exist_ok=True)
            if not backup.exists(): backup.write_text(text, encoding="utf-8")
            generated.write_text(text[:at] + wrapper + text[finish:], encoding="utf-8")
        break
lookup = "/* Generated from tools/character_recovery.json. */\n"
character_recovery.sort(key=lambda e:e["start"])
for e in character_recovery:
    a=e["start"];name=f"fixed_{a:08X}" if e["corrected"] else f"sub_{a:08X}"
    lookup += f"extern void {name}(void);\n"
lookup += f'if(xbox_va>=0x{character_recovery[0]["start"]:08X}u && xbox_va<=0x{character_recovery[-1]["start"]:08X}u) {{\n'
lookup += "static const struct { uint32_t address;recomp_func_t function; } characters[] = {\n"
for e in character_recovery:
    a=e["start"];name=f"fixed_{a:08X}" if e["corrected"] else f"sub_{a:08X}"
    lookup += f"    {{0x{a:08X}u,{name}}},\n"
lookup += "};\nunsigned low=0,high=sizeof characters/sizeof characters[0];\nwhile(low<high){unsigned middle=low+(high-low)/2;\nif(xbox_va<characters[middle].address)high=middle;\nelse if(xbox_va>characters[middle].address)low=middle+1;\nelse return characters[middle].function;}\n}\n"
(project / "src/recomp_character_lookup.inc").write_text(lookup, encoding="utf-8")
