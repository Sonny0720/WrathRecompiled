"""Test the actual translated temple-healing body in a tiny fake guest world."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
source=(root/'src/recomp/gen/recomp_0013.c').read_text()
start=source.index('void sub_0028CC10(void)');end=source.index('\n/**',start)
(root/'tests/temple_healing_guest.inc').write_text(source[start:end])
